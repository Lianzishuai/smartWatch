#include "wifi_uart.h"
#include "watch_services.h"
#include "clock_store.h"
#include "usart.h"
#include <string.h>
#if __has_include("wifi_local.h")
#include "wifi_local.h"
#else
/* 不携带本机配置也可离线构建，设备不会尝试加入示例网络。 */
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#endif

static const char join[]="AT+CWJAP=\"" WIFI_SSID "\",\"" WIFI_PASSWORD "\"\r\n";
static uint8_t ring[512],rx;
static volatile unsigned wr,rd;
static volatile bool fault;

static void listen(void)
{
    if (HAL_UART_Receive_IT(&huart5,&rx,1)!=HAL_OK) fault=true;
}
void wifi_rx_done(void)
{
    unsigned next=(wr+1)%sizeof ring;
    if (next==rd) fault=true;
    else {
        ring[wr]=rx;
        __DMB();
        wr=next;
    }
    listen();
}
void wifi_rx_error(void) { fault=true; }

int board_wifi_read(void)
{
    if (fault) {
        HAL_UART_AbortReceive(&huart5);
        rd=wr;
        fault=false;
        listen();
        return -2;
    }
    if (wr==rd) return -1;
    __DMB();
    uint8_t byte=ring[rd];
    rd=(rd+1)%sizeof ring;
    return byte;
}
static bool send_at(const char *cmd)
{
    /* AT 字符串有静态生命周期，不回显命令，USART1 专供 WatchLink。 */
    return HAL_UART_Transmit_IT(&huart5,(const uint8_t *)cmd,(uint16_t)strlen(cmd))==HAL_OK;
}
/* NTP 报文包含零字节，不能使用 strlen。发送缓冲由时钟任务持有。 */
static bool send_packet(const uint8_t *packet,uint16_t length)
{
    return HAL_UART_Transmit_IT(&huart5,packet,length)==HAL_OK;
}
net_io_t board_network(void)
{
    listen();
    return (net_io_t){send_at,clock_store_save,sizeof(WIFI_SSID)>1 ? join : NULL,send_packet};
}
