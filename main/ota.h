#ifndef OTA_H_
#define OTA_H_ 

#define OTA_URL "https://api.tenclass.net/xiaozhi/ota/"

typedef struct ota ota_t;

ota_t *ota_create(void);

void ota_destroy(ota_t *self);

void ota_send_request(ota_t *self);

/**
 * @brief 获取激活码
 * 
 * @param self 
 * @return char* 如果返回NULL，代表设备已经激活
 */
char* ota_get_activation_code(ota_t *self);

char* ota_get_ws_token(ota_t *self);

char* ota_get_ws_url(ota_t *self);

#endif