#include <ESP8266WiFi.h>
#include <Wire.h>
#include <Adafruit_INA219.h>
#include <LiquidCrystal_I2C.h>
#include <RTClib.h>
#include <DHT.h>

//==================== WiFi配置，修改这里====================
const char* ssid     = "TP-******";
const char* password = "18#####96";
//===========================================================

//蜂鸣器配置（低电平触发蜂鸣器）
#define BEEP_PIN D5
const float battWarnV = 12.00;   //预警电压
const float battAlarmV = 11.80;  //严重低压电压

// LCD 1602 I2C
LiquidCrystal_I2C lcd(0x27,16,2);

// INA219
Adafruit_INA219 ina219;
float busVoltage = 0.0;
float current_mA = 0.0;
float power_W = 0.0;
float soc = 0.0;

//DS3231时钟
RTC_DS3231 rtc;

// ========= DHT11配置 =========
#define DHTPIN D4
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);
float hum = 0;
float temp_env =0;

//12V铅酸电池电压-SOC映射参数
const float vFull = 12.70;
const float vEmpty = 11.80;

//页面变量
int page = 0;
int lastPage = -1;
unsigned long pageTimer = 0;
const unsigned long pageInterval = 4000; //4秒翻一页

//蜂鸣器报警计时器
unsigned long beepTimer = 0;
unsigned long beepInterval = 300;

//能量统计
unsigned long energyTimer = 0;
float totalWh = 0.0;

void setup() {
  Serial.begin(115200);
  Wire.begin(D2,D1); //SDA=D2, SCL=D1

  pinMode(BEEP_PIN, OUTPUT);
  digitalWrite(BEEP_PIN, HIGH); //默认关闭蜂鸣器（低电平蜂鸣器）

  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.print("Solar Monitor");
  delay(1000);

  //初始化INA219
  if (! ina219.begin()){
    lcd.clear();
    lcd.print("INA219 ERROR!");
  }
  ina219.setCalibration_32V_2A();

  //初始化DS3231
  if (!rtc.begin()){
    lcd.clear();
    lcd.print("RTC NO FOUND");
  }
  // =========RTC校时：取消注释执行一次，上传完成后再注释回=========
  //rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));

  //初始化DHT11
  dht.begin();

  //连接WiFi
  lcd.clear();
  lcd.print("WIFI connecting");
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
  }
}

void loop() {
  //能量累计，每1秒累加一次Wh
  if(millis() - energyTimer >= 1000)
  {
    energyTimer = millis();
    totalWh += power_W / 3600.0;
  }

  //自动翻页
  if(millis() - pageTimer > pageInterval){
    pageTimer = millis();
    page++;
    if(page>5) page=0; //总共6页 0~5
  }

  //仅翻页的时候采集数据+刷新屏幕（减少I2C读取压力）
  if(page != lastPage)
  {
    lastPage = page;
    busVoltage = ina219.getBusVoltage_V();
    current_mA = ina219.getCurrent_mA();
    power_W = ina219.getPower_mW() / 1000.0;

    //读取DHT11环境温湿度
    hum = dht.readHumidity();
    temp_env = dht.readTemperature();

    //SOC电量计算
    soc = constrain( map(busVoltage *100, vEmpty*100, vFull*100, 0, 100), 0, 100);

    lcd.clear();
    DateTime now = rtc.now();
    switch(page){
      case 0:
        lcd.setCursor(0,0);
        lcd.print("WIFI OK");
        lcd.setCursor(0,1);
        lcd.print(WiFi.localIP().toString());
        break;

      case 1:
        lcd.setCursor(0,0);
        lcd.print("V:");
        lcd.print(busVoltage,2);
        lcd.print("V");
        lcd.setCursor(0,1);
        lcd.print("I:");
        lcd.print(current_mA/1000.0,2);
        lcd.print("A");
        break;

      case 2:
        lcd.setCursor(0,0);
        if(current_mA>50){
          lcd.print("CHG ");
          lcd.print("+");
        }else if(current_mA < -50){
          lcd.print("DSG ");
          lcd.print("-");
        }else{
          lcd.print("IDLE");
        }
        lcd.print(power_W,1);
        lcd.print("W");
        lcd.setCursor(0,1);
        lcd.print("SOC:");
        lcd.print(soc,0);
        lcd.print("% ");
        break;

      case 3:
        lcd.setCursor(0,0);
        //星期英文缩写
        switch(now.dayOfTheWeek()){
          case 0: lcd.print("Sun"); break;
          case 1: lcd.print("Mon"); break;
          case 2: lcd.print("Tue"); break;
          case 3: lcd.print("Wed"); break;
          case 4: lcd.print("Thu"); break;
          case 5: lcd.print("Fri"); break;
          case 6: lcd.print("Sat"); break;
        }
        lcd.print(" ");
        if(now.hour() <10) lcd.print("0");
        lcd.print(now.hour());
        lcd.print(":");
        if(now.minute()<10) lcd.print("0");
        lcd.print(now.minute());
        lcd.print(" ");
        lcd.print(now.month());
        lcd.print("/");
        lcd.print(now.day());

        lcd.setCursor(0,1);
        lcd.print("T:");
        lcd.print(rtc.getTemperature(),1);
        lcd.print("C");
        break;

      case 4:
        lcd.setCursor(0,0);
        lcd.print("Env T:");
        lcd.print(temp_env,0);
        lcd.print("C");
        lcd.setCursor(0,1);
        lcd.print("Hum:");
        lcd.print(hum,0);
        lcd.print("%RH");
        break;

      case 5: //新增页面：累计能量Wh
        lcd.setCursor(0,0);
        lcd.print("Energy Total");
        lcd.setCursor(0,1);
        lcd.print(totalWh,1);
        lcd.print(" Wh");
        break;
    }
  }

  //双阈值蜂鸣报警
  if(busVoltage < battAlarmV)
  {
    beepInterval = 150; //严重报警：快速滴滴
    if(millis() - beepTimer > beepInterval)
    {
      beepTimer = millis();
      digitalWrite(BEEP_PIN, LOW);
      delay(80);
      digitalWrite(BEEP_PIN, HIGH);
    }
  }else if(busVoltage < battWarnV)
  {
    beepInterval = 400; //预报警：慢速滴滴
    if(millis() - beepTimer > beepInterval)
    {
      beepTimer = millis();
      digitalWrite(BEEP_PIN, LOW);
      delay(80);
      digitalWrite(BEEP_PIN, HIGH);
    }
  }else{
    digitalWrite(BEEP_PIN, HIGH);
  }

  delay(100);
}
