#include <Servo.h>

#include <MFRC522v2.h>
#include <MFRC522DriverSPI.h>
//#include <MFRC522DriverI2C.h>
#include <MFRC522DriverPinSimple.h>
#include <MFRC522Debug.h>
#include <MFRC522Constants.h>

// --- Config ---
#define WRITE_MODE false
#define USE_UID false
#define USE_GRADUAL_SERVO true

const char secretValue[] = "ALEX25AA11BD";  // must be <= 16 chars
byte blockAddr = 52;

// --- Keys ---
MFRC522::MIFARE_Key key;

// constants
const int buttonPin = 5;  // connect button on GPIO5 / D1
const int servoPin = 4;   // attaches the servo on GPIO4 / D2 to the servo object
const int ledPin = 2;     // GPIO2 / D4
// const int RFIDRSTPin = 9;  // GPIO9 / SD2 => RST
// const int ss = 10;         // GPIO10 / SD3  => SDA

const int RFIDRSTPin = 0;  // GPIO0 / D3 => RST
const int ss = 15;         // GPIO15 / D8  => SDA

const int lockedPos = 60;
const int unlockedPos = 140;

const bool useDetach = true;

long t0 = 0, t1 = 0, tcard0 = 0, tcard1 = 0;

Servo myservo;  // create servo object to control a servo
// twelve servo objects can be created on most boards

// MISO = GPIO13 / D6
// MOSI = GPIO12 / D7
// SCK  = GPIO14 / D5

// Learn more about using SPI/I2C or check the pin assigment for your board: https://github.com/OSSLibraries/Arduino_MFRC522v2#pin-layout
MFRC522DriverPinSimple ss_pin(ss);

MFRC522DriverSPI driver{ ss_pin };  // Create SPI driver
//MFRC522DriverI2C driver{};     // Create I2C driver
MFRC522 mfrc522{ driver };  // Create MFRC522 instance

// variables
int buttonState = 0;
int lockState = 0;
int posCrt = 0;  // normally locked (most secure)
int ledState = 0;
bool cardPresent = false;


void moveServo(int targetPos, bool detach) {
  if (detach) {
    myservo.attach(servoPin);
  }
  if (!USE_GRADUAL_SERVO) {
    Serial.println(targetPos);
    myservo.write(targetPos);
    delay(500);
  } else {
    if (posCrt < targetPos) {
      for (int pos = posCrt; pos <= targetPos; pos += 5) {
        myservo.write(pos);
        delay(50);
      }
    } else if (posCrt > targetPos) {
      for (int pos = posCrt; pos >= targetPos; pos -= 5) {
        myservo.write(pos);
        delay(50);
      }
    } else {
      myservo.write(targetPos);
    }
  }
  posCrt = targetPos;
  if (detach) {
    delay(100);
    myservo.detach();
  }
}

void setLed(int state) {
  digitalWrite(ledPin, state);
  ledState = state;
}

void blinkLed(int count) {
  int stateCrt = ledState;
  for (int i = 0; i < count; i++) {
    setLed(!ledState);
    delay(100);
  }
  setLed(stateCrt);
}

void toggleLock() {
  if (lockState == 0) {
    moveServo(lockedPos, useDetach);
    setLed(1);
    Serial.println("locked");
    lockState = 1;
  } else {
    moveServo(unlockedPos, useDetach);
    setLed(0);
    Serial.println("unlocked");
    lockState = 0;
  }
}

// https://randomnerdtutorials.com/esp8266-nodemcu-mfrc522-rfid-reader-arduino/

void initNFC() {
  mfrc522.PCD_Init();                                      // Init MFRC522 board.
  MFRC522Debug::PCD_DumpVersionToSerial(mfrc522, Serial);  // Show details of PCD - MFRC522 Card Reader details.
  Serial.println(F("Scan PICC to see UID, SAK, type, and data blocks..."));
}

void printHex16(const byte* b) {
  for (int i = 0; i < 16; i++) {
    if (b[i] < 0x10) Serial.print('0');
    Serial.print(b[i], HEX);
    Serial.print(i == 15 ? '\n' : ' ');
  }
}

int checkNFC() {
  // Reset the loop if no new card present on the sensor/reader. This saves the entire process when idle.
  if (!mfrc522.PICC_IsNewCardPresent()) {
    return -1;
  }

  // Select one of the cards.
  if (!mfrc522.PICC_ReadCardSerial()) {
    return -1;
  }

  tcard1 = millis();

  if (!cardPresent) {
    // card not already present, but now detected
    cardPresent = true;

    if (WRITE_MODE) {
      if (writeSecretToCard()) {
        Serial.println("Secret written successfully!");
      } else {
        Serial.println("Write failed!");
      }
      return 0;
    } else {
      if ((USE_UID && checkUID()) || (!USE_UID && checkSecret())) {
        return 1;
      } else {
        return 0;
      }
    }
  } else {
    // card already present
    // Start/continue absence debounce window
    if (tcard1 - tcard0 >= 500) {
      // Enough time with no card → consider it removed and re-arm
      cardPresent = false;
    }
  }
  tcard0 = tcard1;
}

void deinitAuth() {
  mfrc522.PCD_StopCrypto1();  // end auth session
}

bool authWith(byte cmd, byte blk) {
  // Always end any previous session
  mfrc522.PCD_StopCrypto1();
  auto st = mfrc522.PCD_Authenticate(cmd, blk, &key, &(mfrc522.uid));
  if (st != MFRC522Constants::STATUS_OK) {
    Serial.print("Auth ");
    Serial.print(cmd == MFRC522Constants::PICC_CMD_MF_AUTH_KEY_A ? 'A' : 'B');
    Serial.print(" failed, code=");
    Serial.println((int)st);
    return false;
  }
  return true;
}

bool authForBlock(byte blk) {
  // Try A first (default), then B. Both use key=FF..FF in your setup.
  if (authWith(MFRC522Constants::PICC_CMD_MF_AUTH_KEY_A, blk)) return true;
  return authWith(MFRC522Constants::PICC_CMD_MF_AUTH_KEY_B, blk);
}



void dumpCardToSerial() {
  MFRC522Debug::PICC_DumpToSerial(mfrc522, Serial, &(mfrc522.uid));
}

bool writeSecretToCard() {
  // --- 1) AUTH → WRITE ---
  if (!authForBlock(blockAddr)) return false;

  byte tx[16];
  memset(tx, ' ', sizeof(tx));
  memcpy(tx, secretValue, min(strlen(secretValue), sizeof(tx)));

  bool ack = mfrc522.MIFARE_Write(blockAddr, tx, 16);
  mfrc522.PCD_StopCrypto1();
  if (!ack) Serial.println("MIFARE_Write reported fail (may be a soft fail)");

  // --- 2) (Optional) Halt + reselect for extra robustness ---
  mfrc522.PICC_HaltA();
  delay(5);
  if (!(mfrc522.PICC_IsNewCardPresent() && mfrc522.PICC_ReadCardSerial())) {
    Serial.println("Reselect failed before verify");
    return false;
  }

  // --- 3) Fresh AUTH → READ (verify) ---
  if (!authForBlock(blockAddr)) return false;

  byte rx[18];
  byte sz = sizeof(rx);
  bool r = mfrc522.MIFARE_Read(blockAddr, rx, &sz);
  mfrc522.PCD_StopCrypto1();

  if (!r) {
    Serial.println("Verify read failed (might be a soft fail");
    // return false;
  }

  Serial.print("WROTE: ");
  printHex16(tx);
  Serial.print("READ : ");
  printHex16(rx);

  if (memcmp(tx, rx, 16) != 0) {
    Serial.println("Mismatch after write!");
    return false;
  }

  Serial.println("Write+verify OK");
  return true;
}


bool checkSecret() {
  if (!authForBlock(blockAddr)) return false;

  byte buffer[18];
  byte size = sizeof(buffer);
  bool ok = mfrc522.MIFARE_Read(blockAddr, buffer, &size);
  mfrc522.PCD_StopCrypto1();
  if (!ok) {
    Serial.println("MIFARE_Read failed (might be a soft fail)");
    //return false;
  }

  // optional: show hex
  for (int i = 0; i < 16; i++) {
    if (buffer[i] < 0x10) Serial.print('0');
    Serial.print(buffer[i], HEX);
    Serial.print(i == 15 ? '\n' : ' ');
  }

  char s[17];
  memcpy(s, buffer, 16);
  s[16] = 0;
  String secret = String(s);
  secret.trim();
  Serial.print("Card secret: ");
  Serial.println(secret);
  return (secret == String(secretValue));
}




bool checkUID() {
  // Dump debug info about the card; PICC_HaltA() is automatically called.
  MFRC522Debug::PICC_DumpToSerial(mfrc522, Serial, &(mfrc522.uid));

  Serial.print("Card UID: ");
  MFRC522Debug::PrintUID(Serial, (mfrc522.uid));
  Serial.println();

  // Save the UID on a String variable
  String uidString = "";
  for (byte i = 0; i < mfrc522.uid.size; i++) {
    if (mfrc522.uid.uidByte[i] < 0x10) {
      uidString += "0";
    }
    uidString += String(mfrc522.uid.uidByte[i], HEX);
  }

  uidString.toUpperCase();
  Serial.println(uidString);

  if (uidString == "958D1A53")  //change here the UID of the card/cards that you want to give access
  {
    return true;
  }
  return false;
}

// main

void setup() {
  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(ledPin, OUTPUT);
  pinMode(RFIDRSTPin, OUTPUT);
  digitalWrite(RFIDRSTPin, 0);
  setLed(0);
  Serial.begin(115200);
  delay(100);
  myservo.attach(servoPin);
  posCrt = 90;
  myservo.write(posCrt);
  delay(1000);
  //  for (int i = 0; i < 10; i++) {
  //    moveServo(lockedPos, useDetach);
  //    moveServo(unlockedPos, useDetach);
  //  }
  //  delay(1000);
  moveServo(lockedPos, useDetach);
  setLed(1);

  digitalWrite(RFIDRSTPin, 1);
  delay(100);

  // set custom key A: A0A1A2A3A4A5
  // for (byte i = 0; i < 6; i++) key.keyByte[i] = 0xA0 + i;
  for (int i = 0; i < 6; i++) key.keyByte[i] = 0xFF;  // FF FF FF FF FF FF

  SPI.begin();
  SPI.setFrequency(1000000);  // 1 MHz

  initNFC();
  delay(2000);
}

void loop() {
  if (buttonState == 0) {
    // button state: released
    if (digitalRead(buttonPin) == 0) {
      // button press detected
      delay(50);  // min 50 ms long button press
      if (digitalRead(buttonPin) == 0) {
        buttonState = 1;
        Serial.println("button pressed");
        toggleLock();
        delay(250);
      }
    }
  } else {
    // button state: pressed
    if (digitalRead(buttonPin) == 1) {
      // button released detected
      delay(50);
      if (digitalRead(buttonPin) == 1) {
        buttonState = 0;
        Serial.println("button released");
        delay(250);
      }
    }
  }

  int grantedState = checkNFC();
  if (grantedState == 1) {
    // authorized access with card
    Serial.println("access granted");
    blinkLed(1);
    toggleLock();
  } else if (grantedState == 0) {
    Serial.println("access denied");
    blinkLed(4);
  }

  t1 = millis();
  if (t1 - t0 >= 5000) {
    t0 = t1;
    Serial.println("reinit NFC");
    initNFC();
  }
}
