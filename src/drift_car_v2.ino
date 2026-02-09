

#include "esp_camera.h"
#include <WiFi.h>
#include "esp_http_server.h"
#include <ps5Controller.h>


const int STEERING_PIN = 12;
const int REAR_MOTOR_PIN = 13;
const int FRONT_MOTOR_PIN = 14;
const int STEERING_CHANNEL = 0;
const int REAR_MOTOR_CHANNEL = 1;
const int FRONT_MOTOR_CHANNEL = 2;
const int PWM_FREQUENCY = 50;
const int PWM_RESOLUTION = 16;

//Replace with your network credentials
const char* ssid = "IOT";
const char* password = "changeme";

#define PART_BOUNDARY "123456789000000000000987654321"

#define CAMERA_MODEL_AI_THINKER


#if defined(CAMERA_MODEL_WROVER_KIT)

#elif defined(CAMERA_MODEL_AI_THINKER)
  #define PWDN_GPIO_NUM     32
  #define RESET_GPIO_NUM    -1
  #define XCLK_GPIO_NUM      0
  #define SIOD_GPIO_NUM     26
  #define SIOC_GPIO_NUM     27
  
  #define Y9_GPIO_NUM       35
  #define Y8_GPIO_NUM       34
  #define Y7_GPIO_NUM       39
  #define Y6_GPIO_NUM       36
  #define Y5_GPIO_NUM       21
  #define Y4_GPIO_NUM       19
  #define Y3_GPIO_NUM       18
  #define Y2_GPIO_NUM        5
  #define VSYNC_GPIO_NUM    25
  #define HREF_GPIO_NUM     23
  #define PCLK_GPIO_NUM     22
#else
  #error "Camera model not selected"
#endif

static const char* _STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;
static const char* _STREAM_BOUNDARY = "\r\n--" PART_BOUNDARY "\r\n";
static const char* _STREAM_PART = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

httpd_handle_t stream_httpd = NULL;

static esp_err_t stream_handler(httpd_req_t *req){
  camera_fb_t * fb = NULL;
  esp_err_t res = ESP_OK;
  size_t _jpg_buf_len = 0;
  uint8_t * _jpg_buf = NULL;
  char * part_buf[64];

  res = httpd_resp_set_type(req, _STREAM_CONTENT_TYPE);
  if(res != ESP_OK){
    return res;
  }

  while(true){
    fb = esp_camera_fb_get();
    if (!fb) {
      Serial.println("Camera capture failed");
      res = ESP_FAIL;
    } else {
      if(fb->width > 400){
        if(fb->format != PIXFORMAT_JPEG){
          bool jpeg_converted = frame2jpg(fb, 80, &_jpg_buf, &_jpg_buf_len);
          esp_camera_fb_return(fb);
          fb = NULL;
          if(!jpeg_converted){
            Serial.println("JPEG compression failed");
            res = ESP_FAIL;
          }
        } else {
          _jpg_buf_len = fb->len;
          _jpg_buf = fb->buf;
        }
      }
    }
    if(res == ESP_OK){
      size_t hlen = snprintf((char *)part_buf, 64, _STREAM_PART, _jpg_buf_len);
      res = httpd_resp_send_chunk(req, (const char *)part_buf, hlen);
    }
    if(res == ESP_OK){
      res = httpd_resp_send_chunk(req, (const char *)_jpg_buf, _jpg_buf_len);
    }
    if(res == ESP_OK){
      res = httpd_resp_send_chunk(req, _STREAM_BOUNDARY, strlen(_STREAM_BOUNDARY));
    }
    if(fb){
      esp_camera_fb_return(fb);
      fb = NULL;
      _jpg_buf = NULL;
    } else if(_jpg_buf){
      free(_jpg_buf);
      _jpg_buf = NULL;
    }
    if(res != ESP_OK){
      break;
    }
  }
  return res;
}


int mapRange(int value, int inMin, int inMax, int outMin, int outMax) {
  return (value - inMin) * (outMax - outMin) / (inMax - inMin) + outMin;
}


void startCameraServer(){
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 80;

  httpd_uri_t index_uri = {
    .uri       = "/",
    .method    = HTTP_GET,
    .handler   = stream_handler,
    .user_ctx  = NULL
  };
  
  if (httpd_start(&stream_httpd, &config) == ESP_OK) {
    httpd_register_uri_handler(stream_httpd, &index_uri);
  }
}

void setup() {
  // Camera config
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.frame_size = FRAMESIZE_SVGA; // Lower resolution for better performance
  config.jpeg_quality = 14;            // Higher value = lower quality, faster
  config.fb_count = 1;

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) return;

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) { delay(200); }
  startCameraServer();

  // Configure PWM pins
  ledcSetup(STEERING_CHANNEL, PWM_FREQUENCY, PWM_RESOLUTION);
  ledcSetup(REAR_MOTOR_CHANNEL, PWM_FREQUENCY, PWM_RESOLUTION);
  ledcSetup(FRONT_MOTOR_CHANNEL, PWM_FREQUENCY, PWM_RESOLUTION);
  ledcAttachPin(STEERING_PIN, STEERING_CHANNEL);
  ledcAttachPin(REAR_MOTOR_PIN, REAR_MOTOR_CHANNEL);
  ledcAttachPin(FRONT_MOTOR_PIN, FRONT_MOTOR_CHANNEL);
  ledcWrite(STEERING_CHANNEL, 5094);
  ledcWrite(REAR_MOTOR_CHANNEL, 4800);
  ledcWrite(FRONT_MOTOR_CHANNEL, 4800);

  ps5.begin("d0:bc:c1:80:d0:6e");
}

void loop() {
  if (!ps5.isConnected()) {
    // Set outputs to safe/neutral if disconnected
    ledcWrite(STEERING_CHANNEL, 5094);
    ledcWrite(REAR_MOTOR_CHANNEL, 4800);
    ledcWrite(FRONT_MOTOR_CHANNEL, 4800);
    delay(20);
    return;
  }

  int steeringInput = ps5.LStickX();
  int throttleInputR2 = ps5.R2Value();
  int throttleInputL2 = ps5.L2Value();

  int steeringOutput = mapRange(steeringInput, -128, 128, 5700, 4460);
  int rearMotorOutput = mapRange(throttleInputR2, 0, 255, 4900, 6554);
  int frontMotorOutput = mapRange(throttleInputR2, 0, 255, 4700, 3277);

  ledcWrite(STEERING_CHANNEL, steeringOutput);
  ledcWrite(REAR_MOTOR_CHANNEL, rearMotorOutput);
  ledcWrite(FRONT_MOTOR_CHANNEL, frontMotorOutput);

  // Reverse logic
  if (ps5.Cross()) {
    ledcWrite(REAR_MOTOR_CHANNEL, 5094);
    for (int i = 5094; i >= 3277; i--) ledcWrite(REAR_MOTOR_CHANNEL, i);
    for (int i = 3277; i <= 5094; i++) ledcWrite(REAR_MOTOR_CHANNEL, i);
    while (ps5.Cross() && ps5.isConnected()) {
      int steeringInput = ps5.LStickX();
      int steeringOutput = mapRange(steeringInput, -128, 128, 5700, 4460);
      ledcWrite(STEERING_CHANNEL, steeringOutput);
      int throttleInputL2 = ps5.L2Value();
      int frontMotorOutput = mapRange(throttleInputL2, 0, 255, 4700, 6654);
      int rearMotorOutput = mapRange(throttleInputL2, 0, 255, 4850, 3277);
      ledcWrite(REAR_MOTOR_CHANNEL, rearMotorOutput);
      ledcWrite(FRONT_MOTOR_CHANNEL, frontMotorOutput);
      delay(10);
    }
  }

  // Disconnect logic
  if (ps5.L1() && ps5.Up()) {
    ledcWrite(STEERING_CHANNEL, 79);
    ledcWrite(REAR_MOTOR_CHANNEL, 50);
    ledcWrite(FRONT_MOTOR_CHANNEL, 80);
    delay(100);
    delay(500);
    ESP.restart();
  }

  delay(20); // ~50 Hz control loop
}
