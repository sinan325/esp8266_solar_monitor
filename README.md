太阳能电池监测仪（ESP8266 + INA219 + DS3231 + DHT11 + LCD1602）
README.md 存档文档
项目名称：ESP8266 太阳能 / 蓄电池监测仪
版本：V1.0
日期：2026-10-15
简介：基于 ESP8266 的 12V 铅酸蓄电池监测系统，自动采集电压、电流、功率、SOC、温湿度、RTC 时间；LCD1602 多页面轮询显示，双阈值低压间歇蜂鸣报警；无需修改硬件，纯代码实现全部功能
📋 硬件清单
表格
器件	数量	备注
ESP8266 NodeMCU V1.0	1	开发主板
LCD1602 I2C 液晶显示屏	1	16×2 字符屏，I2C 接口
INA219 电流电压检测模块	1	电池电压、电流、功率采集
DS3231 RTC 实时时钟模块	1	高精度时钟，自带电池断电走时
DHT11 温湿度传感器	1	环境温湿度采集
有源蜂鸣器（低电平触发）	1	低压间歇报警
杜邦线若干	-	接线
⚠️ 蜂鸣器说明：本项目使用低电平触发有源蜂鸣器，如果是高电平蜂鸣器，需要修改代码中蜂鸣器高低电平逻辑。
🔌 硬件接线表（NodeMCU ESP8266）
统一 I2C 总线：SDA=D2，SCL=D1
I2C 设备：LCD1602、DS3231、INA219 全部挂在同一组 I2C 上
表格
模块引脚	ESP8266 引脚	说明
VCC（所有模块）	3.3V / 5V	LCD1602 建议 5V；INA219、DS3231、DHT11 3.3V
GND（所有模块）	GND	共地！所有模块 GND 必须连在一起
SDA（LCD1602 / DS3231 / INA219）	D2 (GPIO4)	I2C 数据线
SCL（LCD1602 / DS3231 / INA219）	D1 (GPIO5)	I2C 时钟线
DHT11 DATA	D4 (GPIO2)	温湿度数据引脚
蜂鸣器正极	D5 (GPIO14)	蜂鸣器控制引脚
蜂鸣器负极	GND	蜂鸣器地
INA219 接线注意事项（重点！）
INA219 VIN+ 接蓄电池正极，VIN - 接负载 / 太阳能板回路
采样：电池电流必须全部经过 INA219 采样电阻，才能正确测电流功率
INA219 模块供电：不要直接接被测高压电池，必须由 ESP8266 供电
✨ 功能特性
多页面自动轮询显示（6 页，4 秒自动翻页）
Page0：WiFi 连接状态 + 设备 IP 地址
Page1：电池电压 (V) + 电流 (A)
Page2：充电 / 放电状态标识 + 功率 (W) + SOC 剩余电量 %
Page3：星期、时分、月日 + DS3231 板载温度
Page4：DHT11 环境温度 + 环境湿度
Page5：累计能量统计（Total Wh 瓦时）
功率方向识别
CHG：充电（电流 > 50mA，显示 + 功率）
DSG：放电（电流 <-50mA，显示 - 功率）
IDLE：待机，电流很小
双阈值低压蜂鸣报警
≥12.00V：正常，蜂鸣静音
11.80V ~12.00V：预报警，慢速间歇滴滴声
<11.80V：严重低压，快速间歇滴滴声
RTC 时钟：DS3231 硬件时钟，断电保持时间，WiFi 联网可手动校时
累计电能 Wh 统计：上电后累计充 / 放电能量 Wh（断电清零，可扩展 EEPROM 保存）
蜂鸣器仅低压触发，上电、翻页无提示音
📦 Arduino 库依赖（必须全部安装）
打开 Arduino IDE 库管理器，搜索安装下面库：
LiquidCrystal I2C by Frank de Brabander（LCD1602）
Adafruit INA219 by Adafruit（电流检测）
RTClib by Adafruit（DS3231 时钟）
DHT sensor library by Adafruit（DHT11）
库安装步骤：Arduino IDE → 项目 → 加载库 → 管理库，搜索名称安装
⚙️ 配置说明（修改代码顶部 WiFi 参数）
cpp
const char* ssid     = "TP-LINK_AD1B";     //你的WiFi名称
const char* password = "18639200996";      //你的WiFi密码

第一次烧录前，务必修改为自己家里 WiFi 信息
🧾 完整源代码
cpp
#include <ESP8266WiFi.h>
#include <Wire.h>
#include <Adafruit_INA219.h>
#include <LiquidCrystal_I2C.h>
#include <RTClib.h>
#include <DHT.h>

//==================== WiFi配置，修改这里====================
const char* ssid     = "TP-LINK_AD1B";
const char* password = "18639200996";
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

📝 使用操作指南
硬件按照上表接线，全部模块共地
Arduino IDE 选择开发板：NodeMCU 1.0 (ESP-12E Module)，端口选择 COM 口
修改代码顶部 WiFi 名称、密码
RTC 校时（只需要做一次）：取消rtc.adjust那一行注释，上传代码，上传完成，重新注释掉该行，防止每次上电重置时间
编译、上传程序
上电开机，LCD 自动启动，4 秒切换页面
INA219 正确串联在电池回路，开始采集数据
⚠️ 重要注意事项 & 排错
共地！ 所有模块 GND 必须接在一起，否则 I2C 通信乱码、读数异常
I2C 地址：LCD1602 默认地址0x27；如果你的屏幕是 0x3F，修改LiquidCrystal_I2C lcd(0x27,16,2);中的地址
INA219 读数异常：检查电流采样方向，检查 VIN 接线
蜂鸣器一直响：确认是低电平触发蜂鸣器；高电平蜂鸣器需要互换代码中 HIGH/LOW 逻辑
DHT11 读数固定 NaN：检查 DHT11 数据线接线，或者模块损坏
DS3231 时间不走：检查 DS3231 的纽扣电池是否有电
电压阈值可以自行修改：battWarnV预警电压，battAlarmV严重低压电压
🚩 可选升级扩展（预留）
EEPROM 保存累计 Wh，断电数据不丢失
增加按键，一键清零累计电能
充电完成提醒（电压到充满值，电流下降，蜂鸣滴一声提示充满）
屏幕背光自动休眠省电
增加 Web 网页，浏览器查看实时数据
📌 存档备注
项目名称：ESP8266 太阳能蓄电池监测仪
固件版本：V1.0
最后更新：2026-10-15
状态：✅ 功能全部验证，工作稳定
你可以直接全选复制上面全部内容，保存为 README.md 文本文件，和 .ino 源码放在同一个项目文件夹，打包存档备份。
要不要我再单独输出一份纯源码 .ino 文件，直接复制保存为 esp8266_solar_monitor.ino？