#define BLYNK_TEMPLATE_ID "TMPL3MiMtglBV"
#define BLYNK_TEMPLATE_NAME "modular battery"
#define BLYNK_AUTH_TOKEN "DVTG4A1KPeBANjt_isso63wOXbguRat3"


#include <WiFi.h>
#include <BlynkSimpleEsp32.h>

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

char ssid[] = "Wokwi-GUEST";
char pass[] = "";

#define NUM_CELLS 4
//CELL I/P PINS
int cellPins[NUM_CELLS]={34,35,32,33};

//O/P DEVICES
#define RED_LED 2
#define GREEN_LED 4
#define YELLOW_LED 5

#define BUZZER 18
#define RELAY 19
#define RELAY_FEEDBACK 23

//lede array
int ledPins[]={RED_LED,GREEN_LED,YELLOW_LED};
#define NUM_LEDS 3

LiquidCrystal_I2C lcd(0x27,16,2);

//state machine
enum SystemState
{
NORMAL,
DEGRADED,
FAILSAFE,
SHUTDOWN
};
enum FaultSource
{
NO_FAULT,
BATTERY_FAULT,
ADC_FAULT,
RELAY_FAULT,
COMM_FAULT
};
// part 2: FAULT ID'S
enum FaultID
{
FAULT_NONE = 0,
FAULT_BATTERY = 1,
FAULT_ADC = 2,
FAULT_RELAY = 3,
FAULT_COMM = 4,
FAULT_FROZEN_ADC = 5
};

FaultID currentFaultID = FAULT_NONE;

//step 1: TELEMETRY EVENT STRUCTURE
struct TelemetryEvent
{
unsigned long timestamp;

float cell1;
float cell2;
float cell3;
float cell4;

float averageVoltage;
float weakestCell;
float strongestCell;

bool relayStatus;

int faultID;

String state;
};
TelemetryEvent testEvent;

// =====================================================
// FAULT HISTORY
// =====================================================

#define FAULT_HISTORY_SIZE 20

struct FaultHistoryEvent
{
 unsigned long timestamp;

  int faultID;
  int faultCount;
  int severity;

  String faultName;
  String state;

  float riskScore;
  float imbalance;
  float soc;

  String recommendation;
};

FaultHistoryEvent faultHistory[FAULT_HISTORY_SIZE];

int faultHistoryIndex = 0;
int faultHistoryCount = 0;

// EVENT-DRIVEN TELEMETRY
float previousTelemetryCell[NUM_CELLS] = {0};

String previousTelemetryStatus = "NORMAL";
SystemState previousTelemetryState = NORMAL;
FaultID previousTelemetryFaultID = FAULT_NONE;

bool previousTelemetryRelay = false;

const float TELEMETRY_VOLTAGE_CHANGE = 0.05;  // 50 mV

//step 2 : Fixed size offline telemetry queue
#define TELEMETRY_QUEUE_SIZE 10

TelemetryEvent telemetryQueue[TELEMETRY_QUEUE_SIZE];

int queueHead = 0;
int queueTail = 0;
int queueCount = 0;

//step 3 : telemetry queue functions
bool enqueueTelemetry(const TelemetryEvent &event)
{
  if (queueCount < TELEMETRY_QUEUE_SIZE)
  {
    telemetryQueue[queueTail] = event;
    queueTail = (queueTail + 1) % TELEMETRY_QUEUE_SIZE;
    queueCount++;

    return true;
  }
  else
  {
    Serial.println("TELEMETRY QUEUE FULL");
    return false;
  }
}
bool dequeueTelemetry(TelemetryEvent &event)
{
if (queueCount == 0)
{
return false;
}

event = telemetryQueue[queueHead];
queueHead = (queueHead + 1) % TELEMETRY_QUEUE_SIZE;
queueCount--;

return true;
}
// FAILSAFE recovery verification
bool recoveryVerification = false;
unsigned long recoveryStartTime = 0;

const unsigned long FAILSAFE_RECOVERY_DELAY = 5000;

// State transition counter
unsigned long stateTransitionCount = 0;

SystemState currentState = NORMAL;
SystemState previousState = NORMAL;
FaultSource currentFault = NO_FAULT;

// ---------- Sensor Fault Detection ----------
float previousVoltage[NUM_CELLS] = {0};
bool sensorFault = false;

//Raw ADC values
int rawADC[NUM_CELLS];

//Stuck sensor detection
int stuckCounter[NUM_CELLS] = {0};
const int STUCK_LIMIT = 40;

const float MAX_JUMP = 0.5;      // Maximum allowed voltage change
const float MIN_VOLTAGE = 0.5;
const float MAX_VOLTAGE = 4.2;

// TASK 5 - ANALYTICS VARIABLES
float riskScore = 0.0;

unsigned long systemStartTime = 0;
unsigned long uptimeSeconds = 0;

int faultCount = 0;

int severityLevel = 0;
int batteryHealth = 100;

String maintenanceRecommendation = "Battery operating normally";

String telemetrySource = "LIVE";

//BATTERY VARIABLES
float cellVoltage[NUM_CELLS];
float averageVoltage = 0;
float soc = 0;
float imbalance = 0;
float previousImbalance = 0;
float highestVoltage=0;
float lowestVoltage=0;
float threshold = 0.20;
float imbalanceTrendValue = 0.0 ;
float voltageImbalance = 0.0;
byte lcdPage = 0;

//hysteresis flags
bool highVoltageState = false;
bool weakCellState = false;
bool imbalanceState = false;

// variables
int weakestCell = 0;
int strongestCell = 0;
String BatteryStatus ="NORMAL";
String imbalanceTrendStatus ="STABLE";

//recovery delay
bool faultActive = false;
bool relayRecovered = false;
unsigned long recoveryStatusTime = 0;
const unsigned long RECOVERY_DELAY = 3000;//3 SEC

//FAULT DEBOUNCE
bool faultDetected = false;
bool relayTrip = false;

// RELAY MISMATCH DETECTION
bool relayMismatch = false;

unsigned long faultStartTime = 0;
const unsigned long FAULT_DELAY = 2000;// 2SEC

unsigned long failsafeStartTime = 0;
unsigned long recoveryVerifyTime = 0;

const unsigned long FAILSAFE_TIMEOUT = 10000;
const unsigned long VERIFY_TIME = 3000;

bool recoveryVerified = false;

//status debounce
String pendingStatus = "NORMAL";
unsigned long statusChangeTime = 0;
const unsigned long STATUS_DEBOUNCE = 500;

//relay hysteresis
bool relaystate = true;//true=relay ON
const float HIGH_LIMIT = 4.20;
const float LOW_LIMIT = 4.10;

//timer variables
unsigned long previousSensorTime = 0;
unsigned long previousLCDTime = 0;
unsigned long previousBlynkTime = 0;
unsigned long previousRelayTime = 0;

//LCD state machine
unsigned long lcdPageTimer = 0;
#define TOTAL_LCD_PAGES 7

// Time intervals (milliseconds)
const unsigned long SENSOR_INTERVAL = 1000;
const unsigned long LCD_INTERVAL = 500;
const unsigned long BLYNK_INTERVAL = 1000;
const unsigned long RELAY_INTERVAL = 2000;

//LCD Page change every 2 seconds
const unsigned long LCD_PAGE_TIME = 2000;

//communication fault
bool communicationFault = false;
unsigned long communicationFaultStart = 0;
const unsigned long COMM_FAULT_DELAY = 500;

//RSSI Monitoring
int wifiRSSI = -127;

// =====================================================
// WIFI RECONNECTION STATE MACHINE
// =====================================================

enum WiFiState
{
  WIFI_CONNECTED,
  WIFI_DISCONNECTED,
  WIFI_RECONNECTING
};

WiFiState wifiState = WIFI_DISCONNECTED;

unsigned long wifiReconnectStartTime = 0;
unsigned long lastWiFiAttemptTime = 0;

const unsigned long WIFI_RECONNECT_INTERVAL = 5000;  // 5 seconds
const unsigned long WIFI_RECONNECT_TIMEOUT = 10000;  // 10 seconds

// STEP 4: Get state name
const char* getStateName(SystemState state)
{
switch(state)
{
case NORMAL:
return "NORMAL";

case DEGRADED:  
  return "DEGRADED";  

case FAILSAFE:  
  return "FAILSAFE";  

case SHUTDOWN:  
  return "SHUTDOWN";

}

return "UNKNOWN";
}
// =====================================================
// GET FAULT NAME
// =====================================================

const char* getFaultName(FaultID fault)
{
  switch(fault)
  {
    case FAULT_NONE:
      return "NONE";

    case FAULT_BATTERY:
      return "BATTERY";

    case FAULT_ADC:
      return "ADC";

    case FAULT_RELAY:
      return "RELAY";

    case FAULT_COMM:
      return "COMM";

    case FAULT_FROZEN_ADC:
      return "FROZEN_ADC";
  }

  return "UNKNOWN";
}
// STEP 4: Create telemetry event
TelemetryEvent createTelemetryEvent()
{
TelemetryEvent event;

event.timestamp = millis();

event.cell1 = cellVoltage[0];
event.cell2 = cellVoltage[1];
event.cell3 = cellVoltage[2];
event.cell4 = cellVoltage[3];

event.averageVoltage = averageVoltage;

event.weakestCell = lowestVoltage;
event.strongestCell = highestVoltage;

event.relayStatus = relayTrip;

event.faultID = (int)currentFaultID;

event.state = getStateName(currentState);

return event;
}
//step 5 : generate telemetry event
void generateTelemetryEvent()
{
  TelemetryEvent event = createTelemetryEvent();

  if (enqueueTelemetry(event))
  {
    Serial.println("TELEMETRY EVENT QUEUED");
  }
}
//step 7 : Process offline telemetry queue
void processTelemetryQueue()
{
  // Do nothing while Blynk is offline
  if (!Blynk.connected())
  {
    return;
  }

  TelemetryEvent event;

  // Send all queued events, one at a time
  if (queueCount > 0)
  {
    if (dequeueTelemetry(event))
    {
      // Send queued telemetry using EXISTING V0-V11 datastreams

      Blynk.virtualWrite(V0, event.cell1);
      Blynk.virtualWrite(V1, event.cell2);
      Blynk.virtualWrite(V2, event.cell3);
      Blynk.virtualWrite(V3, event.cell4);

      Blynk.virtualWrite(V4, event.averageVoltage);
      Blynk.virtualWrite(V6, event.strongestCell - event.weakestCell);

      Blynk.virtualWrite(V7, String(event.state) + " | QUEUED");

      Blynk.virtualWrite(V8, weakestCell);
      Blynk.virtualWrite(V9, strongestCell);
      
      // V10 = threshold
      // V11 = RSSI
      // These are not stored in TelemetryEvent.

      Serial.println("==============================");
      Serial.println("TELEMETRY EVENT SENT");

      Serial.print("Timestamp: ");
      Serial.println(event.timestamp);

      Serial.print("Cell 1: ");
      Serial.println(event.cell1);

      Serial.print("Cell 2: ");
      Serial.println(event.cell2);

      Serial.print("Cell 3: ");
      Serial.println(event.cell3);

      Serial.print("Cell 4: ");
      Serial.println(event.cell4);

      Serial.print("Average Voltage: ");
      Serial.println(event.averageVoltage);

      Serial.print("Weakest Cell: ");
      Serial.println(event.weakestCell);

      Serial.print("Strongest Cell: ");
      Serial.println(event.strongestCell);

      Serial.print("Relay Status: ");
      Serial.println(event.relayStatus ? "ON" : "OFF");

      Serial.print("Fault ID: ");
      Serial.println(event.faultID);

      Serial.print("State: ");
      Serial.println(event.state);

      Serial.print("Remaining Queue: ");
      Serial.println(queueCount);

      Serial.println("==============================");
    }
  }
}
// =====================================================
// EVENT-DRIVEN TELEMETRY CHECK
// Creates telemetry only when a meaningful change occurs
// =====================================================
void checkTelemetryEvent()
{
  bool meaningfulChange = false;

  // First run: initialize previous values
  static bool firstRun = true;

  if (firstRun)
  {
    for (int i = 0; i < NUM_CELLS; i++)
    {
      previousTelemetryCell[i] = cellVoltage[i];
    }

    previousTelemetryStatus = BatteryStatus;
    previousTelemetryState = currentState;
    previousTelemetryFaultID = currentFaultID;
    previousTelemetryRelay = relayTrip;

    firstRun = false;
    return;
  }

  // -----------------------------------------------------
  // Cell voltage significant change
  // -----------------------------------------------------
  for (int i = 0; i < NUM_CELLS; i++)
  {
    if (abs(cellVoltage[i] - previousTelemetryCell[i])
        >= TELEMETRY_VOLTAGE_CHANGE)
    {
      meaningfulChange = true;
    }
  }

  // -----------------------------------------------------
  // Battery status changed
  // -----------------------------------------------------
  if (BatteryStatus != previousTelemetryStatus)
  {
    meaningfulChange = true;
  }

  // -----------------------------------------------------
  // System state changed
  // -----------------------------------------------------
  if (currentState != previousTelemetryState)
  {
    meaningfulChange = true;
  }

  // -----------------------------------------------------
  // Fault ID changed
  // -----------------------------------------------------
  if (currentFaultID != previousTelemetryFaultID)
  {
    meaningfulChange = true;
  }

  // -----------------------------------------------------
  // Relay state changed
  // -----------------------------------------------------
  if (relayTrip != previousTelemetryRelay)
  {
    meaningfulChange = true;
  }

  // -----------------------------------------------------
  // Generate telemetry ONLY when meaningful change occurs
  // -----------------------------------------------------
  if (meaningfulChange)
  {
    generateTelemetryEvent();

    Serial.println("MEANINGFUL TELEMETRY EVENT DETECTED");
  }

  // -----------------------------------------------------
  // Update previous values
  // -----------------------------------------------------
  for (int i = 0; i < NUM_CELLS; i++)
  {
    previousTelemetryCell[i] = cellVoltage[i];
  }

  previousTelemetryStatus = BatteryStatus;
  previousTelemetryState = currentState;
  previousTelemetryFaultID = currentFaultID;
  previousTelemetryRelay = relayTrip;
}
// =====================================================
// NON-BLOCKING WIFI RECONNECTION STATE MACHINE
// =====================================================

void handleWiFiReconnection()
{
  switch (wifiState)
  {
    // -------------------------------------------------
    // WIFI CONNECTED
    // -------------------------------------------------
    case WIFI_CONNECTED:

      if (WiFi.status() != WL_CONNECTED)
      {
        Serial.println("WiFi connection lost");

        wifiState = WIFI_DISCONNECTED;
        wifiReconnectStartTime = millis();
      }

      break;


    // -------------------------------------------------
    // WIFI DISCONNECTED
    // -------------------------------------------------
    case WIFI_DISCONNECTED:

  if (WiFi.status() == WL_CONNECTED)
  {
    Serial.println("WiFi connection restored");

    wifiState = WIFI_CONNECTED;

    // Try to reconnect Blynk if it is still offline
    if (!Blynk.connected())
    {
      Serial.println("Reconnecting Blynk...");
      Blynk.connect(1000);
    }

    // Verify whether Blynk actually connected
    if (Blynk.connected())
    {
      Serial.println("WiFi/Blynk connection restored");
    }
    else
    {
      Serial.println("WiFi restored, but Blynk is still offline");
    }

    break;
  }

  // Wait before trying again
  if (millis() - lastWiFiAttemptTime >= WIFI_RECONNECT_INTERVAL)
  {
    lastWiFiAttemptTime = millis();

    Serial.println("Starting WiFi reconnection...");

    WiFi.begin(ssid, pass);

    wifiReconnectStartTime = millis();

    wifiState = WIFI_RECONNECTING;
  }

break;

    // -------------------------------------------------
    // WIFI RECONNECTING
    // -------------------------------------------------
    case WIFI_RECONNECTING:

      if (WiFi.status() == WL_CONNECTED)
      {
        Serial.println("===== WIFI RECONNECTED =====");

        wifiState = WIFI_CONNECTED;

        if (!Blynk.connected())
        {
          Serial.println("Reconnecting Blynk...");

          Blynk.connect(1000);
        }

        Serial.println("WiFi/Blynk connection restored");

        break;
      }

      // Reconnection attempt timed out
      if (millis() - wifiReconnectStartTime >= WIFI_RECONNECT_TIMEOUT)
      {
        Serial.println("WiFi reconnection attempt failed");

        WiFi.disconnect();

        wifiState = WIFI_DISCONNECTED;

        lastWiFiAttemptTime = millis();
      }

      break;
  }
}
// =====================================================
// BLYNK RECONNECTION
// =====================================================

void handleBlynkReconnection()
{
  static unsigned long lastBlynkAttempt = 0;

  // WiFi must be connected first
  if (WiFi.status() != WL_CONNECTED)
  {
    return;
  }

  // Already connected
  if (Blynk.connected())
  {
    return;
  }

  // Try every 5 seconds
  if (millis() - lastBlynkAttempt >= 5000)
  {
    lastBlynkAttempt = millis();

    Serial.println("Blynk disconnected - reconnecting...");

    if (Blynk.connect(1000))
    {
      Serial.println("===== BLYNK RECONNECTED =====");
    }
    else
    {
      Serial.println("Blynk reconnection failed");
    }
  }
}
void testWiFiOutage()
{
  Serial.println("===== WIFI OUTAGE TEST =====");

  WiFi.disconnect();

  Serial.println("WiFi DISCONNECTED");
  Serial.println("Blynk should become OFFLINE");
}
//set function
void setup()
{
Serial.begin(115200);
systemStartTime = millis();

lcd.init();
lcd.backlight();

pinMode(RED_LED, OUTPUT);
pinMode(GREEN_LED, OUTPUT);
pinMode(YELLOW_LED, OUTPUT);
pinMode(BUZZER, OUTPUT);
pinMode(RELAY, OUTPUT);
pinMode(RELAY_FEEDBACK, INPUT_PULLUP);
digitalWrite(RELAY, LOW);

WiFi.begin(ssid, pass);

wifiState = WIFI_RECONNECTING;
wifiReconnectStartTime = millis();

Blynk.config(BLYNK_AUTH_TOKEN);

Serial.println("===============================");
Serial.println("===== MODULAR BMS STARTED =====");
Serial.println("===============================");
}
// TASK 5 - BATTERY ANALYTICS
void calculateBatteryAnalytics()
{
  // ---------------------------------------------------
  // 1. VOLTAGE IMBALANCE
  // ---------------------------------------------------

  float maxVoltage = cellVoltage[0];
  float minVoltage = cellVoltage[0];

  for (int i = 1; i < NUM_CELLS; i++)
  {
    if (cellVoltage[i] > maxVoltage)
      maxVoltage = cellVoltage[i];

    if (cellVoltage[i] < minVoltage)
      minVoltage = cellVoltage[i];
  }

  voltageImbalance = maxVoltage - minVoltage;

  // ---------------------------------------------------
  // 2. IMBALANCE TREND
  // ---------------------------------------------------

  if (voltageImbalance > previousImbalance)
  {
    imbalanceTrendStatus = "INCREASING";
  }
  else if (voltageImbalance < previousImbalance)
  {
    imbalanceTrendStatus = "DECREASING";
  }
  else
  {
    imbalanceTrendStatus = "STABLE";
  }

  previousImbalance = voltageImbalance;

  // ---------------------------------------------------
  // 3. SEVERITY LEVEL
  // ---------------------------------------------------

  if (currentState == SHUTDOWN)
  {
    severityLevel = 3;
  }
  else if (currentState == FAILSAFE)
  {
    severityLevel = 3;
  }
  else if (currentState == DEGRADED)
  {
    severityLevel = 2;
  }
  else if (voltageImbalance >= 0.20)
  {
    severityLevel = 1;
  }
  else
  {
    severityLevel = 0;
  }

  // ---------------------------------------------------
  // 4. RISK SCORE
  // ---------------------------------------------------

  float imbalanceRisk = voltageImbalance * 100.0;

  if (imbalanceRisk > 100)
    imbalanceRisk = 100;

  float faultRisk = faultCount * 5.0;

  if (faultRisk > 100)
    faultRisk = 100;

  float socRisk = 100.0 - soc;

  if (socRisk < 0)
    socRisk = 0;

  riskScore =
      (imbalanceRisk * 0.40) +
      (faultRisk * 0.30) +
      (socRisk * 0.30);

  if (riskScore > 100)
    riskScore = 100;

  if (riskScore < 0)
    riskScore = 0;

  // ---------------------------------------------------
  // 5. BATTERY HEALTH
  // ---------------------------------------------------

  batteryHealth = 100 - (int)riskScore;

  if (batteryHealth < 0)
    batteryHealth = 0;

  if (batteryHealth > 100)
    batteryHealth = 100;

  // ---------------------------------------------------
  // 6. MAINTENANCE RECOMMENDATION
  // ---------------------------------------------------

  if (severityLevel == 3)
  {
    maintenanceRecommendation =
        "URGENT: Inspect battery and isolate system";
  }
  else if (severityLevel == 2)
  {
    maintenanceRecommendation =
        "WARNING: Inspect faulty cell and wiring";
  }
  else if (severityLevel == 1)
  {
    maintenanceRecommendation =
        "Monitor cell imbalance and inspect battery";
  }
  else
  {
    maintenanceRecommendation =
        "Battery operating normally";
  }

  // ---------------------------------------------------
  // 7. UPTIME
  // ---------------------------------------------------

  uptimeSeconds =
      (millis() - systemStartTime) / 1000;
}
//read 1 cell voltage
float readVoltage(int pin)
{
return(analogRead(pin)/4095.0)*3.3;
}
//read "ALL" battery cells, instead of writing the v1= readVoltage(CELL1);v2;V3,V4
//USING for(int i=0; i<NUM_CELLS;i++)
void readAllCells()
{
for(int i = 0; i < NUM_CELLS; i++)
{
rawADC[i]=analogRead(cellPins[i]);
cellVoltage[i]=(rawADC[i]/4095.0)*3.3;
}
}
//calculate avg
void calculateAverage()
{
float sum = 0;
for(int i = 0; i < NUM_CELLS; i++)
{
sum += cellVoltage[i];
}

averageVoltage = sum / NUM_CELLS;
}
void checkSensorFault()
{
sensorFault = false;

for(int i = 0; i < NUM_CELLS; i++)  
{  
    if(cellVoltage[i] < MIN_VOLTAGE || cellVoltage[i] > MAX_VOLTAGE)  
    {  
        Serial.print("Range Error Cell ");  
        Serial.println(i + 1);  
        sensorFault = true;  
    }  

    if(rawADC[i] == 0 )  
    {  
        Serial.print("ADC Error Cell ");  
        Serial.println(i + 1);  
        sensorFault = true;  
    }  

    if(previousVoltage[i] != 0)

{
float voltageDifference = abs(cellVoltage[i] - previousVoltage[i]);

// Sudden voltage jump detection  
if(voltageDifference > MAX_JUMP)  
{  
    Serial.print("Jump Error Cell ");  
    Serial.println(i + 1);  
    sensorFault = true;  
}  

// Stuck sensor detection  
if(voltageDifference < 0.001)  
{  
    stuckCounter[i]++;  

    if(stuckCounter[i] >= STUCK_LIMIT)  
    {  
        Serial.print("Stuck Sensor Cell ");  
        Serial.println(i + 1);  
        sensorFault = true;  
    }  
}  
else  
{  
    stuckCounter[i] = 0;  
}

}

previousVoltage[i] = cellVoltage[i];
}
}
// FROZEN ADC DETECTION
void checkFrozenADC()
{
static int previousADC[NUM_CELLS] = {0};

for(int i = 0; i < NUM_CELLS; i++)  
{  
    if(previousADC[i] == rawADC[i])  
    {  
        stuckCounter[i]++;  
    }  
    else  
    {  
        stuckCounter[i] = 0;  
    }  

    if(stuckCounter[i] >= STUCK_LIMIT)  
    {  
        Serial.print("FROZEN ADC DETECTED - Cell ");  
        Serial.println(i + 1);  

        sensorFault = true;  
        currentFault = ADC_FAULT;  
        currentFaultID = FAULT_FROZEN_ADC;  
    }  

    previousADC[i] = rawADC[i];  
}

}
//find weakest cell
void findWeakestCell()
{
lowestVoltage = cellVoltage[0];
weakestCell = 1;

for(int i = 1; i < NUM_CELLS; i++)
{
if(cellVoltage[i] < lowestVoltage)
{
lowestVoltage = cellVoltage[i];
weakestCell = i + 1;
}
}
}
//find strongest cell
void findStrongestCell()
{
highestVoltage = cellVoltage[0];
strongestCell = 1;

for(int i = 1; i < NUM_CELLS; i++)
{
if(cellVoltage[i] > highestVoltage)
{
highestVoltage = cellVoltage[i];
strongestCell = i + 1;
}
}
}
//calculate voltage imbalance
void calculateImbalance()
{
imbalance = highestVoltage - lowestVoltage;
}
//calculate soc
void calculateSOC()
{
soc = (averageVoltage / 4.2)*100;
if(soc> 100)
soc = 100;
if(soc<0)
soc = 0;
}
//imbalance trend
void checkImbalanceTrend()
{
if (imbalance > previousImbalance)
imbalanceTrendStatus = "Increasing";
else if (imbalance < previousImbalance)
imbalanceTrendStatus = "decreasing";
else
imbalanceTrendStatus = "Stable";
previousImbalance = imbalance;
}
void checkBatteryStatus()
{
// Sensor Fault has highest priority
if(sensorFault)
{
BatteryStatus = "SENSOR ERROR";
return;
}

// ---------- Weak Cell Hysteresis ----------  
if(!weakCellState && lowestVoltage < 2.80)  
    weakCellState = true;  

if(weakCellState && lowestVoltage > 2.90)  
    weakCellState = false;  

// ---------- High Voltage Hysteresis ----------  
if(!highVoltageState && highestVoltage > 3.20)  
    highVoltageState = true;  

if(highVoltageState && highestVoltage < 3.10)  
    highVoltageState = false;  

// ---------- Imbalance Hysteresis ----------  
if(!imbalanceState && imbalance > threshold)  
    imbalanceState = true;  

if(imbalanceState && imbalance < (threshold - 0.05))  
    imbalanceState = false;  

// ---------- Determine Status ----------  
String newStatus;  

if(weakCellState)  
{  
    newStatus = "WEAK CELL";  
}  
else if(highVoltageState)  
{  
    newStatus = "HIGH VOLT";  
}  
else if(imbalanceState)  
{  
    newStatus = "IMBALANCE";  
}  
else  
{  
    newStatus = "NORMAL";  
}  

// ---------- Debounce ----------  
if(newStatus != pendingStatus)  
{  
    pendingStatus = newStatus;  
    statusChangeTime = millis();  
}  

if(millis() - statusChangeTime >= STATUS_DEBOUNCE)  
{  
    BatteryStatus = pendingStatus;  
}

}
//RELAY RECOVERY
void relayRecovery()
{
static bool recoveryRunning = false;

if(BatteryStatus != "NORMAL")  
{  
    relayTrip = true;  
    recoveryRunning = false;  
    recoveryStatusTime = millis();  
}  
else  
{  
    if(relayTrip)  
    {  
        if(!recoveryRunning)  
        {  
            recoveryRunning = true;  
            recoveryStatusTime = millis();  
        }  

        if(millis() - recoveryStatusTime >= RECOVERY_DELAY)  
        {  
            relayTrip = false;  
            recoveryRunning = false;  
        }  
    }  
}

}
//RELAY MISMATCH
void checkRelayMismatch()
{
    bool relayFeedback = digitalRead(RELAY_FEEDBACK);

    // Relay feedback should match relayTrip
    bool expectedRelay = relayTrip;

    if(relayFeedback != expectedRelay)
    {
        relayMismatch = true;

        Serial.println("RELAY MISMATCH DETECTED");
    }
    else
    {
        relayMismatch = false;
    }
}
//FAULT DEBOUNCE
void faultDebounce()
{
if(BatteryStatus != "NORMAL")
{
if(!faultDetected)
{
faultDetected = true;
faultStartTime = millis();
}

if(millis() - faultStartTime >= FAULT_DELAY)  
    {  
        relayTrip = true;  
    }  
}  
else  
{  
    faultDetected = false;  
    relayTrip = false;  
}

}
//adaptive Threshold
void adaptiveThreshold()
{
if(soc >= 80)
{
threshold = 0.10;
}
else if(soc >= 40)
{
threshold = 0.20;
}
else
{
threshold = 0.30;
}
}
//led
void controlOutputs()
{
// Turn OFF everything
digitalWrite(RED_LED, LOW);
digitalWrite(GREEN_LED, LOW);
digitalWrite(YELLOW_LED, LOW);
digitalWrite(BUZZER, LOW);

if(currentState == SHUTDOWN)
{
digitalWrite(RELAY, HIGH);
digitalWrite(RED_LED, HIGH);
digitalWrite(BUZZER, HIGH);

return;
}

// Relay
digitalWrite(RELAY, relayTrip ? HIGH : LOW);

// Status indication
if(BatteryStatus == "SENSOR ERROR")
{
digitalWrite(RED_LED, HIGH);
digitalWrite(BUZZER, HIGH);
}
else if(BatteryStatus == "WEAK CELL")
{
digitalWrite(RED_LED, HIGH);
}
else if(BatteryStatus == "HIGH VOLT")
{
digitalWrite(YELLOW_LED, HIGH);
digitalWrite(BUZZER, HIGH);
}
else if(BatteryStatus == "IMBALANCE")
{
digitalWrite(YELLOW_LED, HIGH);
}
else
{
digitalWrite(GREEN_LED, HIGH);
}
}
//battery report
void printReport()
{
Serial.println("-------------");

for(int i = 0; i < NUM_CELLS; i++)
{
Serial.print("Cell ");
Serial.print(i + 1);
Serial.print(" : ");
Serial.print(cellVoltage[i]);
Serial.println(" V");
}
Serial.println("--------------");
Serial.print("Average Voltage : ");
Serial.println(averageVoltage);

Serial.print("Weakest Cell : Cell ");
Serial.print(weakestCell);
Serial.print(" (");
Serial.print(lowestVoltage);
Serial.println(" V)");

Serial.print("Strongest Cell : Cell ");
Serial.print(strongestCell);
Serial.print(" (");
Serial.print(highestVoltage);
Serial.println(" V)");

Serial.print("Voltage Imbalance : ");
Serial.print(imbalance);
Serial.println(" V");

Serial.print("SOC: ");
Serial.print(soc);
Serial.println("%");

Serial.print("Imbalance trend : ");
Serial.println(imbalanceTrendStatus);

Serial.print("BatteryStatus : ");
Serial.println(BatteryStatus);

Serial.print("Threshold : ");
Serial.print(threshold);
Serial.println("v");

Serial.print("Fault Delay : ");
Serial.print(FAULT_DELAY);
Serial.println(" ms ");

Serial.print("Relay Trip : ");
Serial.println(relayTrip ? "YES" : "NO");

Serial.println("\n===== BATTERY ANALYTICS =====");

Serial.print("Fault Count: ");
Serial.println(faultCount);

Serial.print("Voltage Imbalance: ");
Serial.print(voltageImbalance, 3);
Serial.println(" V");

Serial.print("Imbalance Trend: ");
Serial.println(imbalanceTrendStatus);

Serial.print("Risk Score: ");
Serial.print(riskScore, 1);
Serial.println(" %");

Serial.print("Severity Level: ");
Serial.println(severityLevel);

Serial.print("Maintenance: ");
Serial.println(maintenanceRecommendation);

Serial.print("Uptime: ");
Serial.print(uptimeSeconds);
Serial.println(" seconds");

Serial.println("=============================");
}
//blynk update
void updateBlynk()
{
Blynk.virtualWrite(V0, cellVoltage[0]);
Blynk.virtualWrite(V1, cellVoltage[1]);
Blynk.virtualWrite(V2, cellVoltage[2]);
Blynk.virtualWrite(V3, cellVoltage[3]);
Blynk.virtualWrite(V4, averageVoltage);

Blynk.virtualWrite(V5, soc);
Blynk.virtualWrite(V6, imbalance);
Blynk.virtualWrite(V7, String(BatteryStatus) + " | LIVE");
Blynk.virtualWrite(V8, weakestCell);
Blynk.virtualWrite(V9, strongestCell);
Blynk.virtualWrite(V10,threshold);

wifiRSSI = WiFi.RSSI();

Serial.print("RSSI SENT TO BLYNK:");
Serial.println(wifiRSSI);
Blynk.virtualWrite(V11 , wifiRSSI);

}
// TASK 6 - UPDATE ANALYTICS DASHBOARD
void updateAnalyticsBlynk()
{
  Blynk.virtualWrite(V14, riskScore);

  Blynk.virtualWrite(V15, faultCount);

  Blynk.virtualWrite(V16, imbalanceTrendStatus);

  Blynk.virtualWrite(V17, severityLevel);

  Blynk.virtualWrite(V18, uptimeSeconds);

  Blynk.virtualWrite(V19, batteryHealth);

  Blynk.virtualWrite(V20, stateTransitionCount);

  Blynk.virtualWrite(V21, telemetrySource);

  Blynk.virtualWrite(V22, (int)currentFaultID);

  Blynk.virtualWrite(V23, maintenanceRecommendation);

  Blynk.virtualWrite(V24, getStateName(currentState));

  // DEBUG
  Serial.print("BLYNK ANALYTICS -> Fault Count: ");
  Serial.println(faultCount);

  Serial.println("===== BLYNK HISTORY DATA =====");

  Serial.print("Fault Count V15: ");
  Serial.println(faultCount);

  Serial.print("Severity V17: ");
  Serial.println(severityLevel);

  Serial.print("Fault ID V22: ");
  Serial.println((int)currentFaultID);

  Serial.println("==============================");
}
//SERIAL EVENT LOG
void logEvents()
{
static String previousStatus = "";

if(previousStatus != BatteryStatus)  
{  
    Serial.println("-------------------------");  
    Serial.print("Status Changed : ");  
    Serial.println(BatteryStatus);  

    Serial.print("Time : ");  
    Serial.println(millis());  

    if(BatteryStatus == "NORMAL")  
    {  
        Serial.println("Relay Connected");  
    }  
    else  
    {  
        Serial.println("Relay Disconnected");  
    }  

    Serial.println("-------------------------");  

    previousStatus = BatteryStatus;  
}

}
//communication fault
void checkCommunicationFault()
{
if(Blynk.connected())
{
communicationFault = false;
communicationFaultStart = 0;
return;
}

if(communicationFaultStart == 0)  
{  
    communicationFaultStart = millis();  
}  

if(millis() - communicationFaultStart >= COMM_FAULT_DELAY)  
{  
    communicationFault = true;  

    Serial.println("COMMUNICATION FAULT");  
}

}
// STEP 7 : RSSI monitoring
void checkRSSI()
{
if(WiFi.status() == WL_CONNECTED)
{
wifiRSSI = WiFi.RSSI();

Serial.print("WiFi RSSI : ");  
    Serial.print(wifiRSSI);  
    Serial.println(" dBm");  
}  
else  
{  
    wifiRSSI = -127;  

    Serial.println("WiFi RSSI : DISCONNECTED");  
}

}
// FAULT SOURCE DETECTION
void detectFaultSource()
{
currentFault = NO_FAULT;

if(sensorFault)  
{  
    currentFault = ADC_FAULT;  

    if(currentFaultID != FAULT_FROZEN_ADC)  
    {  
        currentFaultID = FAULT_ADC;  
    }  
}  
else if(relayMismatch)  
{  
    currentFault = RELAY_FAULT;  
    currentFaultID = FAULT_RELAY;  
}  
else if(BatteryStatus == "WEAK CELL" ||  
        BatteryStatus == "HIGH VOLT" ||  
        BatteryStatus == "IMBALANCE")  
{  
    currentFault = BATTERY_FAULT;  
    currentFaultID = FAULT_BATTERY;  
}  
else if(communicationFault)  
{  
    currentFault = COMM_FAULT;  
    currentFaultID = FAULT_COMM;  
}  
else  
{  
    currentFaultID = FAULT_NONE;  
}

}
void updateFaultCount()
{
  static FaultID previousFault = FAULT_NONE;

  if (currentFaultID != previousFault)
  {
    if (currentFaultID != FAULT_NONE)
    {
      faultCount++;

      Serial.println("===== NEW FAULT DETECTED =====");

      Serial.print("Fault ID: ");
      Serial.println((int)currentFaultID);

      Serial.print("Fault Name: ");
      Serial.println(getFaultName(currentFaultID));

      Serial.print("Fault Count: ");
      Serial.println(faultCount);

      Serial.println("==============================");
    }

    previousFault = currentFaultID;
  }
}
// =====================================================
// RECORD STRUCTURED FAULT HISTORY
// =====================================================
void recordFaultHistory()
{
  static FaultID previousRecordedFault = FAULT_NONE;

  // Don't record NO FAULT
  if(currentFaultID == FAULT_NONE)
  {
    previousRecordedFault = FAULT_NONE;
    return;
  }

  // Don't record same fault repeatedly
  if(currentFaultID == previousRecordedFault)
  {
    return;
  }

  FaultHistoryEvent event;

  event.timestamp = millis();

  event.faultID = (int)currentFaultID;

  event.faultCount = faultCount;

  event.faultName = getFaultName(currentFaultID);

  event.state = getStateName(currentState);

  event.severity = severityLevel;

  event.riskScore = riskScore;

  event.imbalance = voltageImbalance;

  event.soc = soc;

  event.recommendation = maintenanceRecommendation;

  faultHistory[faultHistoryIndex] = event;

  faultHistoryIndex =
      (faultHistoryIndex + 1) % FAULT_HISTORY_SIZE;

  if(faultHistoryCount < FAULT_HISTORY_SIZE)
  {
    faultHistoryCount++;
  }

  Serial.println("==============================");
  Serial.println("FAULT HISTORY EVENT");

  Serial.print("Timestamp: ");
  Serial.println(event.timestamp);

  Serial.print("Fault ID: ");
  Serial.println(event.faultID);

  Serial.print("Fault: ");
  Serial.println(event.faultName);

  Serial.print("State: ");
  Serial.println(event.state);

  Serial.print("Severity: ");
  Serial.println(event.severity);

  Serial.print("Risk Score: ");
  Serial.println(event.riskScore);

  Serial.print("Imbalance: ");
  Serial.println(event.imbalance);

  Serial.print("SOC: ");
  Serial.println(event.soc);

  Serial.print("Recommendation: ");
  Serial.println(event.recommendation);

  Serial.print("Stored Events: ");
  Serial.println(faultHistoryCount);

  Serial.println("==============================");

  previousRecordedFault = currentFaultID;
}
//UPDATE STATE MACHINE
void updateStateMachine()
{
previousState = currentState;

switch(currentState)  
{  
    // ---------------- NORMAL ----------------  
    case NORMAL:  

        if(currentFault == BATTERY_FAULT)  
        {  
            currentState = DEGRADED;  
        }  
        else if(currentFault == ADC_FAULT ||  
                currentFault == RELAY_FAULT ||  
                currentFault == COMM_FAULT)  
        {  
            currentState = FAILSAFE;  
        }  

        break;  


    // ---------------- DEGRADED ----------------  
    case DEGRADED:  

        if(currentFault == ADC_FAULT ||  
           currentFault == RELAY_FAULT ||  
           currentFault == COMM_FAULT)  
        {  
            currentState = FAILSAFE;  
        }  
        else if(currentFault == NO_FAULT)  
        {  
            currentState = NORMAL;  
        }  

        break;  


    // ---------------- FAILSAFE ----------------  
    case FAILSAFE:  

        // FAILSAFE recovery handled separately
        //by handleFailsafeRecovery()

        break;  


    // ---------------- SHUTDOWN ----------------  
    case SHUTDOWN:  

        // Shutdown is a terminal safety state.  
        // No automatic recovery.  

        break;  
}  

// Log every actual state transition  
logStateTransition(previousState, currentState);

}
// STATE TRANSITION LOG
void logStateTransition(SystemState oldState,
SystemState newState)
{
if(oldState != newState)
{
stateTransitionCount++;

Serial.println("===== STATE TRANSITION =====");  

    Serial.print("Timestamp: ");  
    Serial.println(millis());  

    Serial.print("Previous State: ");  
    Serial.println(getStateName(oldState));  

    Serial.print("New State: ");  
    Serial.println(getStateName(newState));  

    Serial.print("Fault ID: ");  
    Serial.println((int)currentFaultID);  

    Serial.print("Transition #: ");  
    Serial.println(stateTransitionCount);  

    Serial.println("============================");  
}

}
//handleFailsafeRecovery
void handleFailsafeRecovery()
{
// Not in FAILSAFE
if(currentState != FAILSAFE)
{
recoveryVerified = false;
recoveryVerifyTime = 0;
failsafeStartTime = 0;
return;
}

// Start FAILSAFE timer  
if(failsafeStartTime == 0)  
{  
    failsafeStartTime = millis();  

    Serial.println("FAILSAFE STARTED");  
}  

// =================================================  
// STEP 1: Check whether fault is still present  
// =================================================  

if(currentFault != NO_FAULT)  
{  
    recoveryVerified = false;  
    recoveryVerifyTime = 0;  

    // Persistent fault -> SHUTDOWN  
    if(millis() - failsafeStartTime >= FAILSAFE_TIMEOUT)  
    {  
        currentState = SHUTDOWN;  

        Serial.println("FAILSAFE TIMEOUT");  
        Serial.println("SYSTEM -> SHUTDOWN");  
    }  

    return;  
}  

// =================================================  
// STEP 2: Fault disappeared - start verification  
// =================================================  

if(!recoveryVerified)  
{  
    if(recoveryVerifyTime == 0)  
    {  
        recoveryVerifyTime = millis();  

        Serial.println("FAILSAFE RECOVERY VERIFICATION STARTED");  
    }  

    if(millis() - recoveryVerifyTime >= VERIFY_TIME)  
    {  
        recoveryVerified = true;  

        Serial.println("FAILSAFE RECOVERY VERIFIED");  
    }  
}  

// =================================================  
// STEP 3: Return to NORMAL only after verification  
// =================================================  

if(recoveryVerified)  
{  
    currentState = NORMAL;  

    failsafeStartTime = 0;  
    recoveryVerifyTime = 0;  
    recoveryVerified = false;  

    Serial.println("FAILSAFE -> NORMAL");  
}

}
void loop()
{
  handleWiFiReconnection();

  // Keep Blynk connection alive
  if (WiFi.status() == WL_CONNECTED)
  {
    Blynk.run();
  }

  // Reconnect Blynk if WiFi is still connected
  // but Blynk has disconnected
  handleBlynkReconnection();

  unsigned long currentTime = millis();
// =====================================================
// STEP 10 - TEMPORARY WIFI OUTAGE TEST
// Press 'D' in Serial Monitor to disconnect WiFi
// =====================================================
if (Serial.available())
{
char c = Serial.read();

if (c == 'D' || c == 'd')  
{  
  testWiFiOutage();  
}

}

// =====================================================
// READ SENSORS
// =====================================================
if (currentTime - previousSensorTime >= SENSOR_INTERVAL)
{
previousSensorTime = currentTime;

readAllCells();

calculateAverage();
findWeakestCell();
findStrongestCell();
calculateImbalance();
checkImbalanceTrend();
calculateSOC();

adaptiveThreshold();

checkSensorFault();
checkFrozenADC();

checkBatteryStatus();

faultDebounce();
relayRecovery();

// checkRelayMismatch();
//temporarily disabled
checkCommunicationFault();
checkRSSI();

detectFaultSource();

updateFaultCount();

updateStateMachine();

handleFailsafeRecovery();

calculateBatteryAnalytics();

recordFaultHistory();

checkTelemetryEvent();
processTelemetryQueue();

controlOutputs();
logEvents();

updateAnalyticsBlynk();

//printReport();

}

// =====================================================
// UPDATE LCD
// =====================================================
if (currentTime - previousLCDTime >= LCD_INTERVAL)
{
previousLCDTime = currentTime;

displayLCD();

}

// =====================================================
// UPDATE BLYNK EVERY 1 SECOND
// =====================================================
if (currentTime - previousBlynkTime >= BLYNK_INTERVAL)
{
previousBlynkTime = currentTime;

updateBlynk();

}
}
void displayLCD()
{
if (millis() - lcdPageTimer >= LCD_PAGE_TIME)
{
lcdPageTimer = millis();
lcdPage++;

if (lcdPage >= TOTAL_LCD_PAGES)  
        lcdPage = 0;  
}  

lcd.clear();  

switch (lcdPage)  
{  
    case 0:  
        lcd.setCursor(0,0);  
        lcd.print("C1:");  
        lcd.print(cellVoltage[0],2);  

        lcd.setCursor(8,0);  
        lcd.print("C2:");  
        lcd.print(cellVoltage[1],2);  
        break;  

    case 1:  
        lcd.setCursor(0,0);  
        lcd.print("C3:");  
        lcd.print(cellVoltage[2],2);  

        lcd.setCursor(8,0);  
        lcd.print("C4:");  
        lcd.print(cellVoltage[3],2);  
        break;  

    case 2:  
        lcd.setCursor(0,0);  
        lcd.print("Weak:");  
        lcd.print(weakestCell);  

        lcd.setCursor(0,1);  
        lcd.print("Strong:");  
        lcd.print(strongestCell);  
        break;  

    case 3:  
        lcd.setCursor(0,0);  
        lcd.print("SOC:");  
        lcd.print(soc,0);  
        lcd.print("%");  

        lcd.setCursor(0,1);  
        lcd.print("IMB:");  
        lcd.print(imbalance,2);  
        break;  

    case 4:  
        lcd.setCursor(0,0);  
        lcd.print("Status:");  

        lcd.setCursor(0,1);  
        lcd.print(BatteryStatus);  
        break;  

    case 5:  
        lcd.setCursor(0,0);  
        lcd.print("TH:");  
        lcd.print(threshold,2);  

        lcd.setCursor(0,1);  
        lcd.print(imbalanceTrendStatus);  
        break;  

    case 6:  
        lcd.setCursor(0,0);  
        lcd.print("State:");  

     switch(currentState)  
{  
     case NORMAL:  
        lcd.print("NORMAL");  
        break;  

    case DEGRADED:  
        lcd.print("DEGRADED");  
        break;  

    case FAILSAFE:  
        lcd.print("FAILSAFE");  
        break;  

    case SHUTDOWN:  
        lcd.print("SHUTDOWN");  
        break;  
}  

        lcd.setCursor(0,1);  
        lcd.print("Fault:");  

    switch(currentFault)  
{  
    case NO_FAULT:  
        lcd.print("NONE");  
        break;  

    case BATTERY_FAULT:  
        lcd.print("BATTERY");  
        break;  

    case ADC_FAULT:  
        lcd.print("ADC");  
        break;  

    case RELAY_FAULT:  
        lcd.print("RELAY");  
        break;  

    case COMM_FAULT:  
        lcd.print("COMM");  
        break;  
}  
break;  
}

}