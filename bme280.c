/***************************************************************************
Modified BSD License
====================

Copyright © 2016, Andrei Vainik
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.
3. Neither the name of the organization nor the
   names of its contributors may be used to endorse or promote products
   derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS “AS IS” AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL COPYRIGHT HOLDER BE LIABLE FOR ANY
DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

This piece of code was combined from several sources
https://github.com/adafruit/Adafruit_BME280_Library
https://cdn-shop.adafruit.com/datasheets/BST-BME280_DS001-10.pdf
https://projects.drogon.net/raspberry-pi/wiringpi/i2c-library/

Compensation functions and altitude function originally from:
https://github.com/adafruit/Adafruit_BME280_Library/blob/master/Adafruit_BME280.cpp
***************************************************************************
  This is a library for the BME280 humidity, temperature & pressure sensor
  Designed specifically to work with the Adafruit BME280 Breakout
  ----> http://www.adafruit.com/products/2650
  These sensors use I2C or SPI to communicate, 2 or 4 pins are required
  to interface.
  Adafruit invests time and resources providing this open source code,
  please support Adafruit andopen-source hardware by purchasing products
  from Adafruit!
  Written by Limor Fried & Kevin Townsend for Adafruit Industries.
  BSD license, all text above must be included in any redistribution
 ***************************************************************************
****************************************************************************/

#include <stdio.h>
#include <errno.h>
#include <stdint.h>
#include <time.h>
#include <math.h>
#include <stdlib.h>
#include <wiringPiI2C.h>
#include "bme280.h"

#include <unistd.h>


// global vars:
int sleeptime = 60;
char outputFileName[256] = "./tmp.csv";

int main(int argc, char *argv[]) 
  {
  parseCmdLine(argc, argv);

  int fd = wiringPiI2CSetup(BME280_ADDRESS);
  if(fd < 0) 
    {
    fprintf(stderr, "Device not found");
    return -1;
    }

  wiringPiI2CWriteReg8(fd, BME280_REGISTER_CONTROLHUMID, 0x03);   // humidity oversampling x 4
  wiringPiI2CWriteReg8(fd, BME280_REGISTER_CONTROLMEAS, 0x90);    // pressure and temperature oversampling x 8, mode sleep. 

  displayBME280Info(fd);

  bme280_calib_data cal;
  // get calibration data from chip
  readCalibrationData(fd, &cal);
  dumpCalibrationData(&cal);

  while (1)
    {
    wiringPiI2CWriteReg8(fd, BME280_REGISTER_CONTROLMEAS, 0x91);   // pressure and temperature oversampling x 8, mode forced  --> triggers acquisition

    // Poll status until data are available
    int status    = wiringPiI2CReadReg8(fd, BME280_REGISTER_STATUS);
    while ((status & 8) != 0)
    status    = wiringPiI2CReadReg8(fd, BME280_REGISTER_STATUS);

    bme280_raw_data raw;
    getRawData(fd, &raw);
    printf("Raw data:\n");
/*
    printf("\tpmsb:%i\n", raw.pmsb);
    printf("\tplsb:%i\n", raw.plsb);
    printf("\tpxsb:%i\n", raw.pxsb);

    printf("\ttmsb:%i\n", raw.tmsb);
    printf("\ttlsb:%i\n", raw.tlsb);
    printf("\ttxsb:%i\n", raw.txsb);

    printf("\thmsb:%i\n", raw.hmsb);
    printf("\thlsb:%i\n", raw.hlsb);
*/
    printf("\ttemperature: %i\n", raw.temperature);
    printf("\tpressure   : %i\n", raw.pressure);
    printf("\thumidity   : %i\n", raw.humidity);

    // compensate values read
    int32_t t_fine = get_t_fine(&cal, raw.temperature);
    printf("T fine: %i\n", t_fine);
    float t = compensateTemperature(t_fine);                         // temperature in °C
    float p = compensatePressure(raw.pressure, &cal, t_fine) / 100;  // pressure in hPa
    float rh = compensateHumidity(raw.humidity, &cal, t_fine);       // relative humidity in %
    float ah = 6.112*exp((17.67*t)/(t+243.5))*rh*2.1674/(273.15+t);  // absolute humidity in gramm/m³

    time_t t1 = time(0);
    struct tm *currentTime = localtime(&t1);
    char timeString[64];
    strftime(timeString, 64, "%d.%m.%Y\t%R:%S", currentTime);

    // printf("relative humidity:%.2f, absolute humidity:%.2f, pressure:%.2f, temperature:%.2f \n", rh, ah, p, t);

    FILE *pOutfile = fopen(outputFileName, "a+");
//    fprintf(pOutfile, "%02i:%02i:%02i\t", currentTime->tm_hour, currentTime->tm_min, currentTime->tm_sec);
    fprintf(pOutfile, "%s\t", timeString);
    fprintf(pOutfile, "%.2f\t%.2f\t%.2f\t%.2f\n", rh,ah,p,t);
    fclose(pOutfile);

    sleep(sleeptime);
    }
  return 0;
  }


void displayBME280Info(int fd)
	{
	int chipID   = wiringPiI2CReadReg8(fd, BME280_REGISTER_CHIPID);
	int crtl_hum = wiringPiI2CReadReg8(fd, BME280_REGISTER_CONTROLHUMID);
	int config   = wiringPiI2CReadReg8(fd, BME280_REGISTER_CONFIG);
	printf("Chip ID    : %4X\n", chipID);
	printf("Crtl humid : %4X\n", crtl_hum);

	int crtl_meas = wiringPiI2CReadReg8(fd, BME280_REGISTER_CONTROLMEAS);
	int overT =  crtl_meas >> 5;
	int overP = (crtl_meas & 0x1C) >> 2;
	int mode  =  crtl_meas & 3;
	printf("Crtl meas  : %4X\n", crtl_meas);
	printf("   overT   : %4X\n", overT);
	printf("   overP   : %4X\n", overP);
	printf("   mode    : %4X\n", mode);

	printf("Config     : %4X\n", config);

	int status = wiringPiI2CReadReg8(fd, BME280_REGISTER_STATUS);
	printf("Status     : %4X\n", status);
	}


int32_t get_t_fine(bme280_calib_data *cal, int32_t adc_T) 
  {
  int32_t var1, var2;
  var1 = ((((adc_T>>3) - ((int32_t)cal->dig_T1<<1))) * ((int32_t)cal->dig_T2)) >> 11;
  var2 = (((((adc_T>>4) - ((int32_t)cal->dig_T1)) * ((adc_T>>4) - ((int32_t)cal->dig_T1))) >> 12) * ((int32_t)cal->dig_T3)) >> 14;
  return var1 + var2;
  }


void readCalibrationData(int fd, bme280_calib_data *data)
  {
  data->dig_T1 = (uint16_t)wiringPiI2CReadReg16(fd, BME280_REGISTER_DIG_T1);
  data->dig_T2 = (int16_t)wiringPiI2CReadReg16(fd, BME280_REGISTER_DIG_T2);
  data->dig_T3 = (int16_t)wiringPiI2CReadReg16(fd, BME280_REGISTER_DIG_T3);

  data->dig_P1 = (uint16_t)wiringPiI2CReadReg16(fd, BME280_REGISTER_DIG_P1);
  data->dig_P2 = (int16_t)wiringPiI2CReadReg16(fd, BME280_REGISTER_DIG_P2);
  data->dig_P3 = (int16_t)wiringPiI2CReadReg16(fd, BME280_REGISTER_DIG_P3);
  data->dig_P4 = (int16_t)wiringPiI2CReadReg16(fd, BME280_REGISTER_DIG_P4);
  data->dig_P5 = (int16_t)wiringPiI2CReadReg16(fd, BME280_REGISTER_DIG_P5);
  data->dig_P6 = (int16_t)wiringPiI2CReadReg16(fd, BME280_REGISTER_DIG_P6);
  data->dig_P7 = (int16_t)wiringPiI2CReadReg16(fd, BME280_REGISTER_DIG_P7);
  data->dig_P8 = (int16_t)wiringPiI2CReadReg16(fd, BME280_REGISTER_DIG_P8);
  data->dig_P9 = (int16_t)wiringPiI2CReadReg16(fd, BME280_REGISTER_DIG_P9);

  data->dig_H1 = (uint8_t)wiringPiI2CReadReg8(fd, BME280_REGISTER_DIG_H1);
  data->dig_H2 = (int16_t)wiringPiI2CReadReg16(fd, BME280_REGISTER_DIG_H2);
  data->dig_H3 = (uint8_t)wiringPiI2CReadReg8(fd, BME280_REGISTER_DIG_H3);
  data->dig_H4 = (wiringPiI2CReadReg8(fd, BME280_REGISTER_DIG_H4) << 4)   | (wiringPiI2CReadReg8(fd, BME280_REGISTER_DIG_H4+1) & 0xF);
  data->dig_H5 = (wiringPiI2CReadReg8(fd, BME280_REGISTER_DIG_H5+1) << 4) | (wiringPiI2CReadReg8(fd, BME280_REGISTER_DIG_H5) >> 4);
  data->dig_H6 = (int8_t)wiringPiI2CReadReg8(fd, BME280_REGISTER_DIG_H6);
  }


void dumpCalibrationData(bme280_calib_data *data)
  {
  printf("T1: %4x\tT2: %4x\tT3: %4x\n\n", data->dig_T1, data->dig_T2, data->dig_T3);
  printf("P1: %4x\tP2: %4x\tP3: %4x\n",   data->dig_P1, data->dig_P2, data->dig_P3);
  printf("P4: %4x\tP5: %4x\tP6: %4x\n",   data->dig_P4, data->dig_P5, data->dig_P6);
  printf("P7: %4x\tP8: %4x\tP9: %4x\n\n", data->dig_P7, data->dig_P8, data->dig_P9);
  printf("H1: %4x\tH2: %4x\tH3: %4x\n",   data->dig_H1, data->dig_H2, data->dig_H3);
  printf("H4: %4x\tH5: %4x\tH6: %4x\n\n", data->dig_H4, data->dig_H5, data->dig_H6);
  }


float compensateTemperature(int32_t t_fine) 
  {
  float T  = (t_fine * 5 + 128) >> 8;
  return T/100;
  }


float compensatePressure(int32_t adc_P, bme280_calib_data *cal, int32_t t_fine) 
  {
  int64_t var1, var2, p;

  var1 = ((int64_t)t_fine) - 128000;
  var2 = var1 * var1 * (int64_t)cal->dig_P6;
  var2 = var2 + ((var1*(int64_t)cal->dig_P5)<<17);
  var2 = var2 + (((int64_t)cal->dig_P4)<<35);
  var1 = ((var1 * var1 * (int64_t)cal->dig_P3)>>8) + ((var1 * (int64_t)cal->dig_P2)<<12);
  var1 = (((((int64_t)1)<<47)+var1))*((int64_t)cal->dig_P1)>>33;

  if (var1 == 0) 
    {
    return 0;  // avoid exception caused by division by zero
    }
  p = 1048576 - adc_P;
  p = (((p<<31) - var2)*3125) / var1;
  var1 = (((int64_t)cal->dig_P9) * (p>>13) * (p>>13)) >> 25;
  var2 = (((int64_t)cal->dig_P8) * p) >> 19;

  p = ((p + var1 + var2) >> 8) + (((int64_t)cal->dig_P7)<<4);
  return (float)p/256;
  }


float compensateHumidity(int32_t adc_H, bme280_calib_data *cal, int32_t t_fine) 
  {
  int32_t v_x1_u32r;

  v_x1_u32r = (t_fine - ((int32_t)76800));

  v_x1_u32r = (((((adc_H << 14) - (((int32_t)cal->dig_H4) << 20) -
      (((int32_t)cal->dig_H5) * v_x1_u32r)) + ((int32_t)16384)) >> 15) *
         (((((((v_x1_u32r * ((int32_t)cal->dig_H6)) >> 10) *
        (((v_x1_u32r * ((int32_t)cal->dig_H3)) >> 11) + ((int32_t)32768))) >> 10) +
      ((int32_t)2097152)) * ((int32_t)cal->dig_H2) + 8192) >> 14));

  v_x1_u32r = (v_x1_u32r - (((((v_x1_u32r >> 15) * (v_x1_u32r >> 15)) >> 7) *
           ((int32_t)cal->dig_H1)) >> 4));

  v_x1_u32r = (v_x1_u32r < 0) ? 0 : v_x1_u32r;
  v_x1_u32r = (v_x1_u32r > 419430400) ? 419430400 : v_x1_u32r;
  float h = (v_x1_u32r>>12);
  return  h / 1024.0;
  }


void getRawData(int fd, bme280_raw_data *raw)
  {
  wiringPiI2CWrite(fd, 0xf7);

  raw->pmsb = wiringPiI2CRead(fd);
  raw->plsb = wiringPiI2CRead(fd);
  raw->pxsb = wiringPiI2CRead(fd);

  raw->tmsb = wiringPiI2CRead(fd);
  raw->tlsb = wiringPiI2CRead(fd);
  raw->txsb = wiringPiI2CRead(fd);

  raw->hmsb = wiringPiI2CRead(fd);
  raw->hlsb = wiringPiI2CRead(fd);

  raw->temperature = 0;
  raw->temperature = (raw->temperature | raw->tmsb) << 8;
  raw->temperature = (raw->temperature | raw->tlsb) << 8;
  raw->temperature = (raw->temperature | raw->txsb) >> 4;

  raw->pressure = 0;
  raw->pressure = (raw->pressure | raw->pmsb) << 8;
  raw->pressure = (raw->pressure | raw->plsb) << 8;
  raw->pressure = (raw->pressure | raw->pxsb) >> 4;

  raw->humidity = 0;
  raw->humidity = (raw->humidity | raw->hmsb) << 8;
  raw->humidity = (raw->humidity | raw->hlsb);
  }


void parseCmdLine(int argc, char *argv[])
  {
  int arg;
  for (arg = 1; arg < argc; arg++)
    {
    if (argv[arg][0] == '-')
      {
      switch (argv[arg][1])
      {
      case 'i': 
        sleeptime = atoi(&(argv[arg][2]));
        printf("Sleeptime now %i seconds\n", sleeptime);
        break;
      
      case 'f': 
        sscanf(&(argv[arg][2]),"%s", outputFileName);
        printf("Writing output to file %s\n", outputFileName);
        break;

      default:
        fprintf(stderr, "unknown argument %s\n", argv[arg]);
        break;
      }
      }
    }
  }
