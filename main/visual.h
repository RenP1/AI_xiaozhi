#ifndef VISUAL_H
#define VISUAL_H

typedef enum {
    VISUAL_ROLE_USER,
    VISUAL_ROLE_ASSISTANT,
} visual_role_t;

typedef struct visual visual_t;

visual_t *visual_create(void);

void visual_destroy(visual_t *self);

void visual_set_state(visual_t *self, const char *state);

void visual_set_emotion(visual_t *self, const char *emotion);

void visual_set_text(visual_t *self, visual_role_t role, const char *text);

void visual_show_notification(visual_t *self, const char *title, const char *message, int timeout);

/**
 * @brief 显示一个二维码
 * 
 * @param self 
 * @param title 二维码标题，可以为空
 * @param qrcode 二维码内容，为NULL则表示清除二维码
 */
void visual_show_qrcode(visual_t *self, const char* title, const char *qrcode);

#endif