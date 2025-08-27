#include "bsp_board.h"

static bsp_board_t board = {0};

bsp_board_t *bsp_board_get_instance() {
    if (board.board_status == NULL) {
        board.board_status = xEventGroupCreate();
    }

    return &board;
}

bool bsp_board_check_status(bsp_board_t *board, EventBits_t bitmask, TickType_t timeout) { 
    EventBits_t ret = xEventGroupWaitBits(board->board_status, bitmask, pdFALSE, pdTRUE, timeout);
    return (ret & bitmask) == bitmask;
}