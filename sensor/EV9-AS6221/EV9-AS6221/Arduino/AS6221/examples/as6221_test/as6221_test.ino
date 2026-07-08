#include <AS6221.h>
// Connect Vin to 3-5VDC
// Connect GND to ground
// Connect SCL to I2C clock pin (A5 on UNO)
// Connect SDA to I2C data pin (A4 on UNO)

AS6221 as;

void setup()
{
    Serial.begin(115200);
    if (as.begin() != true)
    {
        Serial.print("AS6221 initialize error.\r\n");
        while (1)
            ;
    }
    else
        Serial.print("AS6221 initialize register finished.\r\n");
}

void loop()
{
    float temperature = 0.0;
    temperature = as.GetTemperature();
    Serial.println(temperature);
    delay(100);
}
