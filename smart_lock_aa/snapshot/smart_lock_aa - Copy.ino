#include <Servo.h>

#include <MFRC522v2.h>
#include <MFRC522DriverSPI.h>
//#include <MFRC522DriverI2C.h>
#include <MFRC522DriverPinSimple.h>
#include <MFRC522Debug.h>

// constants
const int buttonPin = 5;  // connect button on GPIO5 / D1
const int servoPin = 4;   // attaches the servo on GPIO4 / D2 to the servo object
const int ledPin = 9;     // GPIO9 / SD2
const int ss = 10;        // GPIO10 / SD3

const int lockedPos = 60;
const int unlockedPos = 130;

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
int posCrt = lockedPos;  // normally locked (most secure)
int ledState = 0;

void moveServo(int targetPos) {
  int pos;
  if (posCrt > targetPos) {
    for (pos = posCrt; pos >= lockedPos; pos -= 1) {
      myservo.write(pos);
      delay(10);
    }
  } else if (posCrt < targetPos) {
    for (pos = posCrt; pos <= lockedPos; pos += 1) {
      myservo.write(pos);
      delay(10);
    }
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
    delay(50);
  }
  setLed(stateCrt);
}

void toggleLock() {
  if (lockState == 0) {
    moveServo(lockedPos);
    setLed(1);
    Serial.println("locked");
    lockState = 1;
  } else {
    moveServo(unlockedPos);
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

int checkNFC() {
  // Reset the loop if no new card present on the sensor/reader. This saves the entire process when idle.
  if (!mfrc522.PICC_IsNewCardPresent()) {
    return -1;
  }

  // Select one of the cards.
  if (!mfrc522.PICC_ReadCardSerial()) {
    return -1;
  }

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

  if (uidString.substring(1) == "BD 31 15 2B")  //change here the UID of the card/cards that you want to give access
  {
    return 1;
  }
  return 0;
}

// main

void setup() {
  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(ledPin, OUTPUT);
  setLed(0);
  myservo.attach(servoPin);
  moveServo(lockedPos);
  setLed(1);
  Serial.begin(9600);
  SPI.begin();
  initNFC();
  delay(3000);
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
}