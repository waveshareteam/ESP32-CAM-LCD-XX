#include "../../config.h"
#if CONFIG_LCD_MODULE_146
#include "Touch_SPD2010.h"
#include "../board/Board_IO.h"

#include <inttypes.h>
#include <stdio.h>
#include "esp_check.h"
#include "esp_rom_sys.h"

SPD2010_Touch touch_data = {0};
static i2c_master_dev_handle_t s_touch;

void I2C_Init(void)
{
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_MASTER_NUM,
        .sda_io_num = I2C_SDA_IO,
        .scl_io_num = I2C_SCL_IO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus));
    Board_IO_Init(bus);

    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = SPD2010_ADDR,
        .scl_speed_hz = I2C_MASTER_FREQ_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &config, &s_touch));
}

static esp_err_t touch_read(uint16_t reg, uint8_t *data, size_t length)
{
    const uint8_t addr[] = {(uint8_t)(reg >> 8), (uint8_t)reg};
    return i2c_master_transmit_receive(s_touch, addr, sizeof(addr), data, length,
                                       I2C_MASTER_TIMEOUT_MS);
}

static esp_err_t touch_command(uint8_t command, uint8_t value)
{
    const uint8_t data[] = {command, 0x00, value, 0x00};
    esp_err_t ret = i2c_master_transmit(s_touch, data, sizeof(data), I2C_MASTER_TIMEOUT_MS);
    esp_rom_delay_us(200);
    return ret;
}

uint8_t Touch_Init(void) {
  SPD2010_Read_cfg();
  return true;
}


uint16_t SPD2010_Read_cfg(void) {
  read_fw_version();
  return 1;
}
// reads sensor and touches
// updates Touch Points
void Touch_Read_Data(void) {
  uint8_t touch_cnt = 0;
  SPD2010_Touch touch = {0};
  if (tp_read_data(&touch) != ESP_OK) {
    touch_data.touch_num = 0;
    return;
  }
  
  /* Expect Number of touched points */
  touch_cnt = (touch.touch_num > SPD2010_TOUCH_MAX_POINTS ? SPD2010_TOUCH_MAX_POINTS : touch.touch_num);
  touch_data.touch_num = touch_cnt;
  /* Fill all coordinates */
  for (int i = 0; i < touch_cnt; i++) {
    touch_data.rpt[i].x = touch.rpt[i].x;
    touch_data.rpt[i].y = touch.rpt[i].y;
    touch_data.rpt[i].weight = touch.rpt[i].weight;
  }
}
bool Touch_Get_xy(uint16_t *x, uint16_t *y, uint16_t *strength, uint8_t *point_num, uint8_t max_point_num){
  /* Read data from touch controller */
  Touch_Read_Data();
  /* Count of points */
  *point_num = (touch_data.touch_num > max_point_num ? max_point_num : touch_data.touch_num);
  for (size_t i = 0; i < *point_num; i++) {
    x[i] = touch_data.rpt[i].x;
    y[i] = touch_data.rpt[i].y;
    if (strength) {
      strength[i] = touch_data.rpt[i].weight;
    }
  }
  /* Clear available touch points count */
  touch_data.touch_num = 0;
  return (*point_num > 0);;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
esp_err_t write_tp_point_mode_cmd(void)
{
    return touch_command(0x50, 0x00);
}

esp_err_t write_tp_start_cmd(void)
{
    return touch_command(0x46, 0x00);
}

esp_err_t write_tp_cpu_start_cmd(void)
{
    return touch_command(0x04, 0x01);
}

esp_err_t write_tp_clear_int_cmd(void)
{
    return touch_command(0x02, 0x01);
}

esp_err_t read_tp_status_length(tp_status_t *tp_status)
{
  uint8_t sample_data[4];
  ESP_RETURN_ON_ERROR(touch_read(0x2000, sample_data, sizeof(sample_data)), "SPD2010", "Status read failed");
  esp_rom_delay_us(200);
  tp_status->status_low.pt_exist = (sample_data[0] & 0x01);
  tp_status->status_low.gesture = (sample_data[0] & 0x02);
  tp_status->status_low.aux = ((sample_data[0] & 0x08)); //aux, cytang
  tp_status->status_high.tic_busy = ((sample_data[1] & 0x80) >> 7);
  tp_status->status_high.tic_in_bios = ((sample_data[1] & 0x40) >> 6);
  tp_status->status_high.tic_in_cpu = ((sample_data[1] & 0x20) >> 5);
  tp_status->status_high.tint_low = ((sample_data[1] & 0x10) >> 4);
  tp_status->status_high.cpu_run = ((sample_data[1] & 0x08) >> 3);
  tp_status->read_len = (sample_data[3] << 8 | sample_data[2]);
  return ESP_OK;
}

esp_err_t read_tp_hdp(tp_status_t *tp_status, SPD2010_Touch *touch)
{
  uint8_t sample_data[4+(10*6)]; // 4 Bytes Header + 10 Finger * 6 Bytes
  uint8_t i, offset;
  uint8_t check_id;
  if (tp_status->read_len < 5 || tp_status->read_len > sizeof(sample_data)) {
    return ESP_ERR_INVALID_SIZE;
  }
  ESP_RETURN_ON_ERROR(touch_read(0x0003, sample_data, tp_status->read_len), "SPD2010", "Point read failed");


  check_id = sample_data[4];
  if ((check_id <= 0x0A) && tp_status->status_low.pt_exist) {
    touch->touch_num = ((tp_status->read_len - 4)/6);
    touch->gesture = 0x00;
    for (i = 0; i < touch->touch_num; i++) {
      offset = i*6;
      touch->rpt[i].id = sample_data[4 + offset];
      touch->rpt[i].x = (((sample_data[7 + offset] & 0xF0) << 4)| sample_data[5 + offset]);
      touch->rpt[i].y = (((sample_data[7 + offset] & 0x0F) << 8)| sample_data[6 + offset]);
      touch->rpt[i].weight = sample_data[8 + offset];
    }
    /* For slide gesture recognize */
    if ((touch->rpt[0].weight != 0) && (touch->down != 1)) {
      touch->down = 1;
      touch->up = 0 ;
      touch->down_x = touch->rpt[0].x;
      touch->down_y = touch->rpt[0].y;
    } else if ((touch->rpt[0].weight == 0) && (touch->down == 1)) {
      touch->up = 1;
      touch->down = 0;
      touch->up_x = touch->rpt[0].x;
      touch->up_y = touch->rpt[0].y;
    }
    /* Dump Log */
    // for (uint8_t finger_num = 0; finger_num < touch->touch_num; finger_num++) {
    //   printf("ID[%d], X[%d], Y[%d], Weight[%d]\n",
    //                 touch->rpt[finger_num].id,
    //                 touch->rpt[finger_num].x,
    //                 touch->rpt[finger_num].y,
    //                 touch->rpt[finger_num].weight);
    // }
  } else if ((check_id == 0xF6) && tp_status->status_low.gesture) {
    if (tp_status->read_len < 7) {
      return ESP_ERR_INVALID_SIZE;
    }
    touch->touch_num = 0x00;
    touch->up = 0;
    touch->down = 0;
    touch->gesture = sample_data[6] & 0x07;
    printf("gesture : 0x%02x\n", touch->gesture);
  } else {
    touch->touch_num = 0x00;
    touch->gesture = 0x00;
  }
  return ESP_OK;
}

esp_err_t read_tp_hdp_status(tp_hdp_status_t *tp_hdp_status)
{
  uint8_t sample_data[8];
  ESP_RETURN_ON_ERROR(touch_read(0xFC02, sample_data, sizeof(sample_data)), "SPD2010", "HDP status read failed");
  tp_hdp_status->status = sample_data[5];
  tp_hdp_status->next_packet_len = (sample_data[2] | sample_data[3] << 8);
  return ESP_OK;
}

esp_err_t Read_HDP_REMAIN_DATA(tp_hdp_status_t *tp_hdp_status)
{
  uint8_t sample_data[32];
  if (!tp_hdp_status->next_packet_len || tp_hdp_status->next_packet_len > sizeof(sample_data)) {
    return ESP_ERR_INVALID_SIZE;
  }
  return touch_read(0x0003, sample_data, tp_hdp_status->next_packet_len);
}

esp_err_t read_fw_version(void)
{
  uint8_t sample_data[18];
	uint16_t DVer;
	uint32_t Dummy, PID, ICName_H, ICName_L;
  ESP_RETURN_ON_ERROR(touch_read(0x2600, sample_data, sizeof(sample_data)), "SPD2010", "Firmware read failed");
	Dummy = ((sample_data[0] << 24) | (sample_data[1] << 16) | (sample_data[3] << 8) | (sample_data[0]));
	DVer = ((sample_data[5] << 8) | (sample_data[4]));
	PID = ((sample_data[9] << 24) | (sample_data[8] << 16) | (sample_data[7] << 8) | (sample_data[6]));
	ICName_L = ((sample_data[13] << 24) | (sample_data[12] << 16) | (sample_data[11] << 8) | (sample_data[10]));    // "2010"
	ICName_H = ((sample_data[17] << 24) | (sample_data[16] << 16) | (sample_data[15] << 8) | (sample_data[14]));    // "SPD"
  printf("Dummy[%" PRIu32 "], DVer[%d], PID[%" PRIu32 "], Name[%" PRIu32 "-%" PRIu32 "]\r\n",
         Dummy, DVer, PID, ICName_H, ICName_L);
  return ESP_OK;
}

esp_err_t tp_read_data(SPD2010_Touch *touch)
{
  tp_status_t tp_status = {0};
  tp_hdp_status_t tp_hdp_status = {0};
  esp_err_t ret = read_tp_status_length(&tp_status);
  if (ret != ESP_OK) {
    return ret;
  }
  if (tp_status.status_high.tic_in_bios) {
    /* Write Clear TINT Command */
    ESP_RETURN_ON_ERROR(write_tp_clear_int_cmd(), "SPD2010", "Clear interrupt failed");
    /* Write CPU Start Command */
    return write_tp_cpu_start_cmd();
  } else if (tp_status.status_high.tic_in_cpu) {
    /* Write Touch Change Command */
    ESP_RETURN_ON_ERROR(write_tp_point_mode_cmd(), "SPD2010", "Point mode failed");
    /* Write Touch Start Command */
    ESP_RETURN_ON_ERROR(write_tp_start_cmd(), "SPD2010", "Touch start failed");
    /* Write Clear TINT Command */
    return write_tp_clear_int_cmd();
  } else if (tp_status.status_high.cpu_run && tp_status.read_len == 0) {
    return write_tp_clear_int_cmd();
  } else if (tp_status.status_low.pt_exist || tp_status.status_low.gesture) {
    /* Read HDP */
    ret = read_tp_hdp(&tp_status, touch);
    if (ret != ESP_OK) {
      return ret;
    }
hdp_done_check:
    /* Read HDP Status */
    ret = read_tp_hdp_status(&tp_hdp_status);
    if (ret != ESP_OK) {
      return ret;
    }
    if (tp_hdp_status.status == 0x82) {
      /* Clear INT */
      return write_tp_clear_int_cmd();
    }
    else if (tp_hdp_status.status == 0x00) {
      /* Read HDP Remain Data */
      ESP_RETURN_ON_ERROR(Read_HDP_REMAIN_DATA(&tp_hdp_status), "SPD2010", "Remaining data read failed");
      goto hdp_done_check;
    }
  } else if (tp_status.status_high.cpu_run && tp_status.status_low.aux) {
    return write_tp_clear_int_cmd();
  }

  return ESP_OK;
}
#endif
