#include <driver/gpio.h>
#include <driver/gptimer.h>
#include <esp_task_wdt.h>

gptimer_handle_t ten_ms = NULL;

#define feedbackPotentiometer 2  // (D0/A0)
#define pushButton 3             // (D1)
#define L298_1 21                // (D6)
#define L298_2 20                // (D7)
#define LED 9                    // (D9)
#define WDT_TIMEOUT 2            // time in seconds for the watchdog to activate

volatile int ledCounter = 0;
volatile bool ledControl = false;
volatile bool executeMotorTest = false;
volatile int printerCounter = 0;
volatile int previousAnalogValue = 0;
volatile int currentAnalogValue = 0;
volatile bool spinUP = false;
volatile bool spinDOWN = false;
volatile bool startStop = false;
volatile int rampTestControl = 0;
volatile int buttonValue = 0;
volatile bool controlState = false;
volatile int controlVariable = 0;
volatile int results_accumulated[155];
volatile int referenceValue[155];
volatile int resultsCounter = 0;
volatile bool canPrint = false;
volatile bool printOnce = false;

esp_err_t createTimer(
  gptimer_handle_t *timer,
  uint32_t resolution_hz,
  uint64_t alarm_count,
  gptimer_alarm_cb_t callback) {
  gptimer_config_t config = {
    .clk_src = GPTIMER_CLK_SRC_DEFAULT,
    .direction = GPTIMER_COUNT_UP,
    .resolution_hz = resolution_hz,
  };

  ESP_ERROR_CHECK(gptimer_new_timer(&config, timer));

  gptimer_event_callbacks_t cbs = {
    .on_alarm = callback,
  };

  ESP_ERROR_CHECK(gptimer_register_event_callbacks(*timer, &cbs, NULL));

  gptimer_alarm_config_t alarm = {
    .alarm_count = alarm_count,
    .reload_count = 0,
    .flags = {
      .auto_reload_on_alarm = true,
    },
  };

  ESP_ERROR_CHECK(gptimer_set_alarm_action(*timer, &alarm));
  ESP_ERROR_CHECK(gptimer_enable(*timer));
  ESP_ERROR_CHECK(gptimer_start(*timer));

  return ESP_OK;
}

bool IRAM_ATTR ten_ms_callback(
  gptimer_handle_t ten_ms,
  const gptimer_alarm_event_data_t *edata,
  void *user_ctx) {
  ledCounter++;
  //executeMotorTest = true;
  rampTestControl++;
  printerCounter++;
  return false;
}

void setup() {
  pinMode(pushButton, INPUT_PULLUP);
  pinMode(L298_1, OUTPUT);
  pinMode(L298_2, OUTPUT);
  pinMode(LED, OUTPUT);
  analogReadResolution(12);

  esp_task_wdt_config_t wdt_config = {
    .timeout_ms = WDT_TIMEOUT * 1000,
    .idle_core_mask = 0,
    .trigger_panic = true,
  };
  //Serial.begin(115200);
  esp_err_t err = esp_task_wdt_reconfigure(&wdt_config);
  //Serial.println(esp_err_to_name(err));
  ESP_ERROR_CHECK(err);
  ESP_ERROR_CHECK(esp_task_wdt_add(NULL));
  // 100000 is 100Khz (10us). Then * 1000 = 10 ms
  createTimer(
    &ten_ms,
    100000,
    1000,
    ten_ms_callback);

  Serial.begin(115200);
  currentAnalogValue = analogRead(feedbackPotentiometer);
  if (currentAnalogValue >= 49 && currentAnalogValue <= 4051) {
    spinUP = true;
    spinDOWN = false;
  } else if (currentAnalogValue < 49) {
    spinUP = true;
    spinDOWN = false;
  } else if (currentAnalogValue > 4051) {
    spinUP = false;
    spinDOWN = true;
  }
}

void loop() {
  esp_task_wdt_reset();
  blinkLED();
  //motorTest();
  rampTest();
  printValues();
}
void blinkLED() {
  if (ledCounter >= 20) {
    ledCounter = 0;
    ledControl = !ledControl;
    digitalWrite(LED, ledControl);
  }
}
void motorTest() {
  if (executeMotorTest) {
    executeMotorTest = false;
    currentAnalogValue = analogRead(feedbackPotentiometer);
    if (!digitalRead(pushButton)) {
      startStop = !startStop;
    }
    if (startStop) {
      if (currentAnalogValue <= 50) {
        spinUP = true;
        spinDOWN = false;
      } else if (currentAnalogValue >= 4050) {
        spinDOWN = true;
        spinUP = false;
      }
      if (spinUP) {
        digitalWrite(L298_2, LOW);
        digitalWrite(L298_1, HIGH);
        //analogWrite(L298_2, 0);
        //analogWrite(L298_1, 230);
      } else if (spinDOWN) {
        digitalWrite(L298_1, LOW);
        digitalWrite(L298_2, HIGH);
        //analogWrite(L298_1, 0);
        //analogWrite(L298_2, 230);
      }
    } else {
      digitalWrite(L298_2, LOW);
      digitalWrite(L298_1, LOW);
    }
  }
}
void printValues() {
  /*if (printerCounter >= 2) {
    printerCounter = 0;
    Serial.print(controlVariable);
    Serial.print(",");
    Serial.println(currentAnalogValue);
  }*/
  if(canPrint){
    for(int i = 0; i < 155; i++){
      if(results_accumulated[i] != 0){
        Serial.print(results_accumulated[i]);
        Serial.print(",");
        Serial.println(referenceValue[i]);
        results_accumulated[i] = 0;
        referenceValue[i] = 0;
      }      
    }
    canPrint = false;
    
  }
  
}
void rampTest() {
  if (rampTestControl >= 1) {
    rampTestControl = 0;
    currentAnalogValue = analogRead(feedbackPotentiometer);
    if(controlState == false){
      buttonValue = !digitalRead(pushButton);
      if(buttonValue){
        controlState= true;
      }
      
    }
    
    if(buttonValue == 0 && currentAnalogValue >= 50) {  // take potentiometer to minimum value
      digitalWrite(L298_1, LOW);
      digitalWrite(L298_2, HIGH);
      fillArray();
    }else if(buttonValue == 1 && currentAnalogValue <= 4050) {
      digitalWrite(L298_2, LOW);
      digitalWrite(L298_1, HIGH);
      fillArray();
      controlVariable = 4095;
    }else if(buttonValue == 0 && currentAnalogValue < 50) {  // when reached minimum, stop motor
      digitalWrite(L298_1, LOW);
      digitalWrite(L298_2, LOW);
      if(printOnce){
        canPrint = true;
        printOnce = false;
        resultsCounter = 0;
      }      
    }else if(buttonValue == 1 && currentAnalogValue > 4050) {
      controlState = false;
      controlVariable = 0;         
      printOnce= true;
    }
  }
}
void fillArray(){
  referenceValue[resultsCounter] = controlVariable;
  results_accumulated[resultsCounter] = currentAnalogValue; 
  resultsCounter++;
}