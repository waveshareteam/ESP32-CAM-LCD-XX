#pragma once
#include <stdbool.h>
#include "driver/i2c_master.h"

/********************* I2C *********************/
#define I2C_SCL_IO                  23         /*!< GPIO number used for I2C master clock */
#define I2C_SDA_IO                  25         /*!< GPIO number used for I2C master data  */
#define I2C_MASTER_NUM              0         /*!< I2C master i2c port number, the number of i2c peripheral interfaces available will depend on the chip */
#define I2C_MASTER_FREQ_HZ          400000    /*!< I2C master clock frequency */
#define I2C_MASTER_TIMEOUT_MS       1000


void I2C_Init(void);


#define SPD2010_ADDR                    (0x53)
#define SPD2010_TOUCH_MAX_POINTS            (5)

typedef struct {
  uint8_t id;
  uint16_t x;
  uint16_t y;

  
  uint8_t weight;
} tp_report_t;

typedef struct{
  tp_report_t rpt[10];
  uint8_t touch_num;     // Number of touch points
  uint8_t pack_code;
  uint8_t down;
  uint8_t up;
  uint8_t gesture;
  uint16_t down_x;
  uint16_t down_y;
  uint16_t up_x;
  uint16_t up_y;
}SPD2010_Touch;

typedef struct {
  uint8_t none0;
  uint8_t none1;
  uint8_t none2;
  uint8_t cpu_run;
  uint8_t tint_low;
  uint8_t tic_in_cpu;
  uint8_t tic_in_bios;
  uint8_t tic_busy;
} tp_status_high_t;

typedef struct {
  uint8_t pt_exist;
  uint8_t gesture;
  uint8_t key;
  uint8_t aux;
  uint8_t keep;
  uint8_t raw_or_pt;
  uint8_t none6;
  uint8_t none7;
} tp_status_low_t;

typedef struct {
  tp_status_low_t status_low;
  tp_status_high_t status_high;
  uint16_t read_len;
} tp_status_t;
typedef struct {
  uint8_t status;
  uint16_t next_packet_len;
} tp_hdp_status_t;


extern SPD2010_Touch touch_data;

uint8_t Touch_Init(void);
uint16_t SPD2010_Read_cfg(void); 
void Touch_Read_Data(void);
bool Touch_Get_xy(uint16_t *x, uint16_t *y, uint16_t *strength, uint8_t *point_num, uint8_t max_point_num);

//
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SPD2010 函数
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
esp_err_t write_tp_point_mode_cmd(void);
esp_err_t write_tp_start_cmd(void);
esp_err_t write_tp_cpu_start_cmd(void);
esp_err_t write_tp_clear_int_cmd(void);
esp_err_t read_tp_status_length(tp_status_t *tp_status);
esp_err_t read_tp_hdp(tp_status_t *tp_status, SPD2010_Touch *touch);
esp_err_t read_tp_hdp_status(tp_hdp_status_t *tp_hdp_status);
esp_err_t Read_HDP_REMAIN_DATA(tp_hdp_status_t *tp_hdp_status);
esp_err_t read_fw_version(void);
esp_err_t tp_read_data(SPD2010_Touch *touch);
