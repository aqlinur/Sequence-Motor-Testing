#include <Keypad.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// Pin definitions
const int RELAY_1 = 18;
const int RELAY_2 = 17;
const int RELAY_3 = 16;

// Keypad setup
const byte ROWS = 4;
const byte COLS = 4;
char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};
byte rowPins[ROWS] = {15, 14, 13, 12};
byte colPins[COLS] = {27, 26, 25, 33};
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// OLED setup
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// System parameters
unsigned long TimeWash_Start = 8;
unsigned long TimeWash_Stop = 2;
unsigned long TimeSpin_Start = 3;
unsigned long TimeSpin_Stop = 2;
unsigned long Spin = 10;
unsigned long Cycle_Time = 15;
unsigned long DeadTime = 4;
unsigned long Total = 3;
unsigned long Maxs = 53;

// Timing variables
const unsigned long MINUTE_MS = 60000;        
unsigned long RELAY1_ON_TIME;    
unsigned long RELAY1_OFF_TIME;   
unsigned long RELAY2_ON_TIME;    
unsigned long RELAY2_OFF_TIME;   
unsigned long RELAY3_ON_TIME;   
unsigned long RELAY3_OFF_TIME;  
unsigned long RELAY3_START_TIME;  
unsigned long ALL_OFF_TIME;       
unsigned long OFF_DURATION;        
unsigned long TOTAL_CYCLES;
unsigned long MAX_DURATION;

enum SystemState {
  SYSTEM_IDLE,
  MENU_MODE,
  INPUT_MODE,
  WASH_PHASE,
  SPIN_PHASE,
  ALL_OFF,
  EMERGENCY_STOP,
  MAX_DURATION_REACHED,
  SPIN_ONLY_MODE  // State baru untuk mode heat run spin
};

SystemState currentState = SYSTEM_IDLE;
unsigned long cycleStartTime = 0;
unsigned long totalStartTime = 0;
unsigned long relay12CycleStart = 0;
unsigned long relay3CycleStart = 0;
unsigned long spinOnlyStartTime = 0;  // Waktu mulai mode spin only
bool relay1State = false;
bool relay2State = false;
bool relay3State = false;
int relay12Phase = 0;
int completedCycles = 0;
bool systemActive = false;
bool parametersSet = true;

// Menu variables
int currentMenu = 0;
const int MENU_ITEMS = 9;
String menuItems[MENU_ITEMS] = {
  "Wash Start Time",
  "Wash Stop Time", 
  "Spin Start Time",
  "Spin Stop Time",
  "Spin Start Min",
  "Cycle Time Min",
  "Dead Time Min",
  "Total Cycles",
  "Max Duration Min"
};
unsigned long* menuValues[MENU_ITEMS] = {
  &TimeWash_Start, &TimeWash_Stop, &TimeSpin_Start, &TimeSpin_Stop,
  &Spin, &Cycle_Time, &DeadTime, &Total, &Maxs
};

String inputBuffer = "";
bool inputMode = false;
int currentInputMenu = 0;

void setup() {
  Serial.begin(115200);
  
  // Initialize OLED
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("SSD1306 allocation failed"));
    for(;;);
  }
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  
  // Initialize pins
  pinMode(RELAY_1, OUTPUT);
  pinMode(RELAY_2, OUTPUT);
  pinMode(RELAY_3, OUTPUT);
  
  digitalWrite(RELAY_1, LOW);
  digitalWrite(RELAY_2, LOW);
  digitalWrite(RELAY_3, LOW);
  
  calculateTimingParameters();
  
  showSplashScreen();
  delay(2000);
  showMainScreen();
}

void loop() {
  char key = keypad.getKey();
  
  if (key) {
    handleKeypadInput(key);
  }
  
  if (systemActive) {
    checkMaxDuration();
    if (systemActive) {
      if (currentState == SPIN_ONLY_MODE) {
        handleSpinOnlyMode();
      } else {
        runCycle();
        handleRelayOperations();
      }
    }
    updateRunningDisplay();
  } else {
    if (!inputMode && currentState == SYSTEM_IDLE) {
      updateIdleDisplay();
    }
  }
  
  delay(50);
}

void handleKeypadInput(char key) {
  if (inputMode) {
    handleInputMode(key);
  } else {
    handleNormalMode(key);
  }
}

void handleNormalMode(char key) {
  switch(key) {
    case 'A': // Enter menu atau Edit value
      if (currentState == SYSTEM_IDLE) {
        currentState = MENU_MODE;
        currentMenu = 0;
        showMenuScreen();
      } else if (currentState == MENU_MODE) {
        inputMode = true;
        currentInputMenu = currentMenu;
        inputBuffer = String(*menuValues[currentInputMenu]);
        currentState = INPUT_MODE;
        showInputScreen();
      }
      break;
      
    case 'B': // Start system
      if (currentState == SYSTEM_IDLE) {
        startSystem();
      }
      break;
      
    case 'C': // Emergency stop
      if (systemActive) {
        emergencyStop();
      }
      break;
      
    case 'D': // Reset system atau Back
      if (currentState == EMERGENCY_STOP) {
        resetSystem();
      } else if (currentState == MENU_MODE) {
        currentState = SYSTEM_IDLE;
        showMainScreen();
      } else if (currentState == SYSTEM_IDLE) {
        // Tambahan: Mode heat run spin saat di state IDLE tekan D
        startSpinOnlyMode();
      }
      break;
      
    case '*': // Previous menu (in menu mode)
      if (currentState == MENU_MODE) {
        currentMenu = (currentMenu - 1 + MENU_ITEMS) % MENU_ITEMS;
        showMenuScreen();
      }
      break;
      
    case '#': // Next menu (in menu mode)
      if (currentState == MENU_MODE) {
        currentMenu = (currentMenu + 1) % MENU_ITEMS;
        showMenuScreen();
      }
      break;
  }
}

void handleInputMode(char key) {
  if (key >= '0' && key <= '9') {
    inputBuffer += key;
    showInputScreen();
  } else if (key == '*') { // Backspace
    if (inputBuffer.length() > 0) {
      inputBuffer.remove(inputBuffer.length() - 1);
      showInputScreen();
    }
  } else if (key == '#') { // Enter
    if (inputBuffer.length() > 0) {
      *menuValues[currentInputMenu] = inputBuffer.toInt();
      calculateTimingParameters();
      inputBuffer = "";
      inputMode = false;
      currentState = MENU_MODE;
      showMenuScreen();
      
      // Tampilkan konfirmasi
      display.clearDisplay();
      display.setTextSize(1);
      display.setCursor(0, 0);
      display.println("VALUE SAVED!");
      display.display();
      delay(1000);
      showMenuScreen();
    }
  } else if (key == 'D') { // Cancel
    inputBuffer = "";
    inputMode = false;
    currentState = MENU_MODE;
    showMenuScreen();
  } else if (key == 'A') { // Clear input
    inputBuffer = "";
    showInputScreen();
  }
}

void calculateTimingParameters() {
  // Relay 1 & 2 menggunakan Time Wash
  RELAY1_ON_TIME = TimeWash_Start * 1000;
  RELAY1_OFF_TIME = TimeWash_Stop * 1000;
  RELAY2_ON_TIME = TimeWash_Start * 1000;
  RELAY2_OFF_TIME = TimeWash_Stop * 1000;
  
  // Relay 3 menggunakan Time Spin
  RELAY3_ON_TIME = TimeSpin_Start * 1000;
  RELAY3_OFF_TIME = TimeSpin_Stop * 1000;
  
  RELAY3_START_TIME = Spin * MINUTE_MS;
  ALL_OFF_TIME = Cycle_Time * MINUTE_MS;
  OFF_DURATION = DeadTime * MINUTE_MS;
  TOTAL_CYCLES = Total;
  MAX_DURATION = Maxs * MINUTE_MS;
}

// Fungsi baru untuk mode heat run spin
void startSpinOnlyMode() {
  currentState = SPIN_ONLY_MODE;
  systemActive = true;
  spinOnlyStartTime = millis();
  totalStartTime = millis();
  
  // Mulai dengan relay3 nyala
  digitalWrite(RELAY_1, LOW);
  digitalWrite(RELAY_2, LOW);
  digitalWrite(RELAY_3, HIGH);
  relay1State = false;
  relay2State = false;
  relay3State = true;
  
  display.clearDisplay();
  display.setTextSize(2);
  display.setCursor(0, 20);
  display.println("SPIN ONLY");
  display.println("MODE");
  display.display();
  delay(1000);
}

// Fungsi baru untuk mengontrol mode spin only
void handleSpinOnlyMode() {
  unsigned long currentTime = millis();
  unsigned long phaseTime = currentTime - spinOnlyStartTime;
  
  if (relay3State) {
    // Relay3 sedang ON, cek apakah sudah waktunya OFF
    if (phaseTime >= RELAY3_ON_TIME) {
      digitalWrite(RELAY_3, LOW);
      spinOnlyStartTime = currentTime;
      relay3State = false;
    }
  } else {
    // Relay3 sedang OFF, cek apakah sudah waktunya ON
    if (phaseTime >= RELAY3_OFF_TIME) {
      digitalWrite(RELAY_3, HIGH);
      spinOnlyStartTime = currentTime;
      relay3State = true;
    }
  }
}

void showSplashScreen() {
  display.clearDisplay();
  display.setTextSize(2);
  display.setCursor(0, 0);
  display.println("MOTOR");
  display.println("CONTROL");
  display.setTextSize(1);
  display.setCursor(0, 50);
  display.println("Press A for Menu");
  display.display();
}

void showMainScreen() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("SYSTEM READY");
  display.println("------------");
  display.print("Wash: ");
  display.print(TimeWash_Start);
  display.print("/");
  display.print(TimeWash_Stop);
  display.println("s");
  display.print("Spin: ");
  display.print(TimeSpin_Start);
  display.print("/");
  display.print(TimeSpin_Stop);
  display.println("s");
  display.print("Cycle: ");
  display.print(Total);
  display.print(" Max:");
  display.print(Maxs);
  display.println("m");
  display.println("------------");
  display.println("A:Menu B:Start");
  display.println("C:Stop D:SpinOnly");
  display.display();
}

void showMenuScreen() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("SETTINGS MENU");
  display.println("------------");
  display.print("> ");
  display.println(menuItems[currentMenu]);
  display.print("Value: ");
  display.println(*menuValues[currentMenu]);
  display.println("------------");
  display.println("*:Prev #:Next");
  display.println("A:Edit D:Back");
  display.display();
}

void showInputScreen() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("ENTER VALUE");
  display.println("------------");
  display.print(menuItems[currentInputMenu]);
  display.println(":");
  display.setTextSize(2);
  display.setCursor(0, 30);
  
  if (inputBuffer.length() > 0) {
    display.println(inputBuffer);
  } else {
    display.println("_");
  }
  
  display.setTextSize(1);
  display.setCursor(0, 50);
  display.println("0-9:Input *:Del");
  display.println("#:Enter D:Cancel");
  display.display();
}

void updateIdleDisplay() {
  static unsigned long lastUpdate = 0;
  if (millis() - lastUpdate > 5000) {
    showMainScreen();
    lastUpdate = millis();
  }
}

void updateRunningDisplay() {
  static unsigned long lastDisplayUpdate = 0;
  unsigned long currentTime = millis();
  
  if (currentTime - lastDisplayUpdate < 1000) return;
  lastDisplayUpdate = currentTime;
  
  unsigned long totalElapsed = (currentTime - totalStartTime) / 1000;
  unsigned long totalRemaining = MAX_DURATION / 1000 - totalElapsed;
  
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  
  if (currentState == SPIN_ONLY_MODE) {
    display.print("SPIN ONLY MODE");
  } else {
    display.print("RUNNING");
    display.print(" C:");
    display.print(completedCycles + 1);
    display.print("/");
    display.print(TOTAL_CYCLES);
  }
  
  display.setCursor(0, 10);
  display.print("Time: ");
  display.print(totalRemaining / 60);
  display.print("m ");
  display.print(totalRemaining % 60);
  display.print("s");
  
  display.setCursor(0, 20);
  display.print("State: ");
  switch(currentState) {
    case WASH_PHASE: 
      display.print("WASHING"); 
      break;
    case SPIN_PHASE: 
      display.print("SPINNING"); 
      break;
    case ALL_OFF: 
      display.print("PAUSED"); 
      break;
    case SPIN_ONLY_MODE:
      display.print("SPIN ONLY");
      break;
    default: 
      display.print("UNKNOWN"); 
      break;
  }
  
  display.setCursor(0, 30);
  display.print("Relay1/2: ");
  display.print(relay1State ? "ON " : "OFF");
  display.print(" /");
  display.print(relay2State ? "ON " : "OFF");
  
  display.setCursor(0, 40);
  display.print("Relay3: ");
  display.print(relay3State ? "ON" : "OFF");
  
  // Tampilkan timer aktif
  display.setCursor(0, 50);
  if (currentState == WASH_PHASE) {
    unsigned long washTime = (currentTime - relay12CycleStart) / 1000;
    display.print("Wash Timer: ");
    display.print(washTime);
    display.print("s");
  } else if (currentState == SPIN_PHASE || currentState == SPIN_ONLY_MODE) {
    unsigned long spinTime = (currentTime - (currentState == SPIN_ONLY_MODE ? spinOnlyStartTime : relay3CycleStart)) / 1000;
    display.print("Spin Timer: ");
    display.print(spinTime);
    display.print("s");
  }
  
  display.display();
}

void startSystem() {
  currentState = WASH_PHASE;
  systemActive = true;
  cycleStartTime = millis();
  totalStartTime = millis();
  relay12CycleStart = cycleStartTime;
  completedCycles = 0;
  relay12Phase = 0;
  
  // Mulai dengan relay1 nyala (wash phase)
  digitalWrite(RELAY_1, HIGH);
  digitalWrite(RELAY_2, LOW);
  digitalWrite(RELAY_3, LOW);
  relay1State = true;
  relay2State = false;
  relay3State = false;
  
  display.clearDisplay();
  display.setTextSize(2);
  display.setCursor(0, 20);
  display.println("STARTING");
  display.println("SYSTEM");
  display.display();
  delay(1000);
}

void emergencyStop() {
  systemActive = false;
  currentState = EMERGENCY_STOP;
  
  digitalWrite(RELAY_1, LOW);
  digitalWrite(RELAY_2, LOW);
  digitalWrite(RELAY_3, LOW);
  
  display.clearDisplay();
  display.setTextSize(2);
  display.setCursor(0, 0);
  display.println("EMERGENCY");
  display.println("STOP!");
  display.setTextSize(1);
  display.setCursor(0, 50);
  display.println("Press D to Reset");
  display.display();
}

void resetSystem() {
  currentState = SYSTEM_IDLE;
  systemActive = false;
  showMainScreen();
}

void checkMaxDuration() {
  unsigned long currentTime = millis();
  unsigned long totalElapsed = currentTime - totalStartTime;
  
  if (totalElapsed >= MAX_DURATION) {
    systemActive = false;
    currentState = MAX_DURATION_REACHED;
    
    digitalWrite(RELAY_1, LOW);
    digitalWrite(RELAY_2, LOW);
    digitalWrite(RELAY_3, LOW);
    
    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.println("MAX DURATION");
    display.println("REACHED!");
    display.setCursor(0, 40);
    display.println("System Stopped");
    display.display();
    delay(3000);
    showMainScreen();
  }
}

void runCycle() {
  unsigned long currentTime = millis();
  unsigned long elapsedTime = currentTime - cycleStartTime;
  
  switch (currentState) {
    case WASH_PHASE:
      if (elapsedTime >= RELAY3_START_TIME) {
        currentState = SPIN_PHASE;
        relay3CycleStart = currentTime;
        
        // Matikan relay wash, nyalakan relay spin
        digitalWrite(RELAY_1, LOW);
        digitalWrite(RELAY_2, LOW);
        digitalWrite(RELAY_3, HIGH);
        relay1State = false;
        relay2State = false;
        relay3State = true;
      }
      break;
      
    case SPIN_PHASE:
      if (elapsedTime >= ALL_OFF_TIME) {
        currentState = ALL_OFF;
        digitalWrite(RELAY_1, LOW);
        digitalWrite(RELAY_2, LOW);
        digitalWrite(RELAY_3, LOW);
        relay1State = false;
        relay2State = false;
        relay3State = false;
      }
      break;
      
    case ALL_OFF:
      if (elapsedTime >= (ALL_OFF_TIME + OFF_DURATION)) {
        completedCycles++;
        
        if (completedCycles >= TOTAL_CYCLES) {
          systemActive = false;
          currentState = SYSTEM_IDLE;
          display.clearDisplay();
          display.setTextSize(1);
          display.setCursor(0, 0);
          display.println("ALL CYCLES");
          display.println("COMPLETED!");
          display.display();
          delay(3000);
          showMainScreen();
        } else {
          currentState = WASH_PHASE;
          cycleStartTime = currentTime;
          relay12CycleStart = currentTime;
          relay12Phase = 0;
          
          // Mulai cycle baru dengan wash phase
          digitalWrite(RELAY_1, HIGH);
          digitalWrite(RELAY_2, LOW);
          digitalWrite(RELAY_3, LOW);
          relay1State = true;
          relay2State = false;
          relay3State = false;
        }
      }
      break;
      
    default:
      break;
  }
}

void handleRelayOperations() {
  unsigned long currentTime = millis();
  
  if (currentState == WASH_PHASE) {
    handleWashPhase(currentTime);
  }
  
  if (currentState == SPIN_PHASE) {
    handleSpinPhase(currentTime);
  }
}

void handleWashPhase(unsigned long currentTime) {
  unsigned long phaseTime = currentTime - relay12CycleStart;
  
  switch (relay12Phase) {
    case 0: // Relay1 ON
      if (phaseTime >= RELAY1_ON_TIME) {
        digitalWrite(RELAY_1, LOW);
        relay12CycleStart = currentTime;
        relay12Phase = 1;
        relay1State = false;
      }
      break;
      
    case 1: // Relay1 OFF, Relay2 ON
      if (phaseTime >= RELAY1_OFF_TIME) {
        digitalWrite(RELAY_2, HIGH);
        relay12CycleStart = currentTime;
        relay12Phase = 2;
        relay2State = true;
      }
      break;
      
    case 2: // Relay2 ON
      if (phaseTime >= RELAY2_ON_TIME) {
        digitalWrite(RELAY_2, LOW);
        relay12CycleStart = currentTime;
        relay12Phase = 3;
        relay2State = false;
      }
      break;
      
    case 3: // Relay2 OFF, Relay1 ON
      if (phaseTime >= RELAY2_OFF_TIME) {
        digitalWrite(RELAY_1, HIGH);
        relay12CycleStart = currentTime;
        relay12Phase = 0;
        relay1State = true;
      }
      break;
  }
}

void handleSpinPhase(unsigned long currentTime) {
  unsigned long phaseTime = currentTime - relay3CycleStart;
  
  if (relay3State) {
    // Relay3 sedang ON, cek apakah sudah waktunya OFF
    if (phaseTime >= RELAY3_ON_TIME) {
      digitalWrite(RELAY_3, LOW);
      relay3CycleStart = currentTime;
      relay3State = false;
    }
  } else {
    // Relay3 sedang OFF, cek apakah sudah waktunya ON
    if (phaseTime >= RELAY3_OFF_TIME) {
      digitalWrite(RELAY_3, HIGH);
      relay3CycleStart = currentTime;
      relay3State = true;
    }
  }
}