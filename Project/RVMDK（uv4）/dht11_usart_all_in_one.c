/**
 * ************************************************************************
 * dht11_usart_all_in_one.c —— 单文件模板：DHT11 温湿度 -> 串口上报上位机
 * ---------------------------------------------------------------------------
 * 【全新单文件模板：原有 main.c、bsp_key_beep*.c、bsp_usart_echo.c、
 *   bsp_usart_cmd.c/.h、app_main*.c、usart_cmd_all_in_one.c 全部保持不动】
 * 【本文件自带 main()，工程里只需让这一个 .c 参与编译】
 *
 * 功能：每 2 秒读一次 DHT11，把温湿度通过 USART1(115200 8N1) 发到上位机，
 *       串口助手打开 COM 口即可看到，格式：
 *           Humi: 52.1 %RH   Temp: 24.12 C
 *       读失败时发 "DHT11 ERR n"，n 为错误码，便于排查接线/时序。
 *
 * 【时钟：SysTick】沿用之前的做法，SysTick 1ms 中断维护 s_ms_ticks；
 *   再用 SYSTICK_VAL(72MHz 下每 us 72 个计数) 换算出微秒级单调时基，
 *   DHT11 的 20ms 起始信号、40us 采样点、超时判定全靠它，主循环不阻塞。
 *
 * 硬件依据（奥松《DHT11 说明书》2022/12 + 野火指南者原理图）：
 *   - 单总线 SDA，必须开漏/三态 IO + 上拉电阻(典型 4.7k，板上 R8 2.7K)
 *   - 供电 3.3~5.5V；上电需等待 >=2s 完成初始化；通信最小间隔 2s
 *   - 起始：主机拉低 18~30ms(取 20ms)，然后切输入上拉释放总线
 *   - 响应：传感器 83us 低 + 87us 高
 *   - 数据位：50~58us 低 + "0" 23~27us 高 / "1" 68~74us 高，取 40us 处采样
 *   - 40bit 高位先传：湿度整数、湿度小数、温度整数、温度小数(Bit7 符号位)、校验和
 *     校验和 = 前四字节之和的低 8 位
 *   - 原理图 U16「DHT11/DS18B20」接口：1 VDD / 2 DATA / 3 NC / 4 GND，
 *     DATA 接 PE6，板上 3V3 供电
 *   - USART1：PA9(TX)/PA10(RX) 经 CH340G(U6)，PA9/PA10 无重映射
 *
 * 纯寄存器实现，不调用 STM32 标准库，不用往工程里加任何库文件。
 * 只发送不接收，因此本文件不占用 USART1_IRQHandler。
 * ************************************************************************
 */

#include <stdint.h>

/* --------------------------- 可改的参数 ----------------------------------- */
#define DHT_HCLK            72000000UL   /* HCLK = SYSCLK = 72MHz */
#define SYST_HZ             1000UL       /* SysTick 中断 1ms 一次 */
#define SYST_RELOAD         (DHT_HCLK / SYST_HZ - 1UL)   /* 71999 */
#define DHT_BAUD            115200UL
#define DHT_REPORT_MS       2000UL       /* 上报周期，说明书要求 >=2s */
#define DHT_INIT_WAIT_MS    2000UL       /* 上电等待传感器初始化 >=2s */
#define DHT_START_MS        20UL         /* 起始信号拉低 18~30ms */
#define DHT_SAMPLE_US       40UL         /* 位采样点：'0' 高 23~27us，'1' 高 68~74us */
#define DHT_RESP_TIMEOUT    200UL        /* 响应阶段超时(us) */
#define DHT_BIT_TIMEOUT     100UL        /* 位阶段超时(us) */
#define DHT_BANNER          1u           /* 1=上电打印提示 */

/* DHT11 单总线引脚：默认 PE6（原理图 U16 接口 DATA）。
 * 换到别的引脚只需改下面 4 个宏 + DHT_PORT_BASE 对应的 GPIO 基址。 */
#define DHT_PORT_BASE       0x40011800UL  /* GPIOE */
#define DHT_RCC_EN          (1UL << 6)    /* RCC_APB2ENR.IOPEEN */
#define DHT_PIN             (1UL << 6)    /* PE6 */
#define DHT_CRL_SHIFT       24u           /* PE6 在 CRL bits[27:24] */

/* --------------------------- 寄存器地址 ----------------------------------- */
#define RCC_BASE            0x40021000UL
#define GPIOA_BASE          0x40010800UL
#define USART1_BASE         0x40013800UL
#define SYSTICK_BASE        0xE000E010UL

#define RCC_APB2ENR         (*(volatile uint32_t *)(RCC_BASE     + 0x18UL))
#define GPIOA_CRH           (*(volatile uint32_t *)(GPIOA_BASE   + 0x04UL))
#define GPIOA_ODR           (*(volatile uint32_t *)(GPIOA_BASE   + 0x0CUL))

#define USART1_SR           (*(volatile uint32_t *)(USART1_BASE  + 0x00UL))
#define USART1_DR           (*(volatile uint32_t *)(USART1_BASE  + 0x04UL))
#define USART1_BRR          (*(volatile uint32_t *)(USART1_BASE  + 0x08UL))
#define USART1_CR1          (*(volatile uint32_t *)(USART1_BASE  + 0x0CUL))
#define USART1_CR2          (*(volatile uint32_t *)(USART1_BASE  + 0x10UL))
#define USART1_CR3          (*(volatile uint32_t *)(USART1_BASE  + 0x14UL))

#define SYSTICK_CTRL        (*(volatile uint32_t *)(SYSTICK_BASE + 0x00UL))
#define SYSTICK_LOAD        (*(volatile uint32_t *)(SYSTICK_BASE + 0x04UL))
#define SYSTICK_VAL         (*(volatile uint32_t *)(SYSTICK_BASE + 0x08UL))

/* DHT11 所在 GPIO 端口的寄存器（偏移：CRL 0x00 / IDR 0x08 / ODR 0x0C / BSRR 0x10） */
#define DHT_CRL             (*(volatile uint32_t *)(DHT_PORT_BASE + 0x00UL))
#define DHT_IDR             (*(volatile uint32_t *)(DHT_PORT_BASE + 0x08UL))
#define DHT_ODR             (*(volatile uint32_t *)(DHT_PORT_BASE + 0x0CUL))
#define DHT_BSRR            (*(volatile uint32_t *)(DHT_PORT_BASE + 0x10UL))

/* ----------------------------- 位定义 ------------------------------------- */
#define RCC_IOPAEN          (1UL << 2)
#define RCC_USART1EN        (1UL << 14)

#define SR_TXE              (1UL << 7)
#define CR1_TE              (1UL << 3)
#define CR1_UE              (1UL << 13)

#define SYST_ENABLE         (1UL << 0)
#define SYST_TICKINT        (1UL << 1)
#define SYST_CLKSOURCE      (1UL << 2)   /* 1=内核时钟 HCLK */

/* -------------------- 中断与主循环之间传递的数据 -------------------------- */
static volatile uint32_t s_ms_ticks = 0UL;   /* SysTick 1ms 时基 */

/* ------------------------------ 微秒时基 ---------------------------------- */
/* 用毫秒计数 + SysTick 当前值拼出单调递增的微秒计数（72MHz 下每 us 72 个计数）。
 * 连读两次 s_ms_ticks 是为了避开 1ms 中断在读取 VAL 前后发生造成的错位。 */
static uint32_t Dht_NowUs(void)
{
    uint32_t a, b, val;

    do {
        a   = s_ms_ticks;
        val = SYSTICK_VAL;
        b   = s_ms_ticks;
    } while (a != b);

    return a * 1000UL + (SYST_RELOAD - val) / 72UL;
}

static void Dht_DelayUs(uint32_t us)
{
    uint32_t t0 = Dht_NowUs();
    while ((uint32_t)(Dht_NowUs() - t0) < us) { }
}

/* 等待总线变成期望电平，超时返回 0 */
static uint8_t Dht_WaitLevel(uint8_t high, uint32_t timeout_us)
{
    uint32_t t0 = Dht_NowUs();

    while ((uint32_t)(Dht_NowUs() - t0) < timeout_us) {
        uint8_t now = (DHT_IDR & DHT_PIN) ? 1u : 0u;
        if (now == high) {
            return 1u;
        }
    }
    return 0u;
}

/* ------------------------------ 串口发送 ---------------------------------- */
static void Uart_SendByte(uint8_t ch)
{
    while ((USART1_SR & SR_TXE) == 0UL) { }
    USART1_DR = (uint32_t)ch;
}

static void Uart_SendStr(const char *str)
{
    while (*str != '\0') {
        Uart_SendByte((uint8_t)*str);
        str++;
    }
}

static void Uart_SendUint(uint32_t v)
{
    char buf[12];
    uint8_t n = 0u;
    uint8_t i;

    if (v == 0UL) {
        Uart_SendByte('0');
        return;
    }
    while (v > 0UL) {
        buf[n++] = (char)('0' + (v % 10UL));
        v /= 10UL;
    }
    for (i = n; i > 0u; i--) {
        Uart_SendByte((uint8_t)buf[i - 1u]);
    }
}

/* 定点小数打印：v 为放大 10 倍(dp=1)或 100 倍(dp=2)后的值，可带负号 */
static void Uart_SendFixed(int32_t v, uint8_t dp)
{
    uint32_t div;
    uint32_t a;

    div = (dp == 2u) ? 100u : 10u;
    if (v < 0) {
        Uart_SendByte('-');
        a = (uint32_t)(-v);
    } else {
        a = (uint32_t)v;
    }
    Uart_SendUint(a / div);
    Uart_SendByte('.');
    if (dp == 2u) {
        Uart_SendByte((uint8_t)('0' + (a % 100u) / 10u));
        Uart_SendByte((uint8_t)('0' + (a % 10u)));
    } else {
        Uart_SendByte((uint8_t)('0' + (a % 10u)));
    }
}

/* --------------------------- DHT11 单总线 --------------------------------- */
static void Dht_ModeOutput(void)
{
    DHT_CRL &= ~(0xFUL << DHT_CRL_SHIFT);
    DHT_CRL |=  (0x3UL << DHT_CRL_SHIFT);   /* 通用推挽输出 50MHz */
}

static void Dht_ModeInputPullUp(void)
{
    DHT_CRL &= ~(0xFUL << DHT_CRL_SHIFT);
    DHT_CRL |=  (0x8UL << DHT_CRL_SHIFT);   /* 上拉/下拉输入 */
    DHT_ODR |= DHT_PIN;                     /* ODR=1 选上拉 */
}

/* 返回 0 成功；1 无响应低 / 2 无响应高 / 3 起始位超时 / 4 位超时 / 5 校验错 */
static uint8_t Dht_Read(uint8_t *data)
{
    uint8_t i, j, bit, byte, sum;

    /* 起始信号：拉低 20ms，再切输入上拉释放总线（靠板上 2.7K 上拉变高） */
    Dht_ModeOutput();
    DHT_BSRR = (DHT_PIN << 16);             /* 输出低 */
    Dht_DelayUs(DHT_START_MS * 1000UL);
    Dht_ModeInputPullUp();

    /* 响应信号：83us 低 + 87us 高，随后进入第 1 位的 50us 低 */
    if (Dht_WaitLevel(0u, DHT_RESP_TIMEOUT) == 0u) return 1u;
    if (Dht_WaitLevel(1u, DHT_RESP_TIMEOUT) == 0u) return 2u;
    if (Dht_WaitLevel(0u, DHT_RESP_TIMEOUT) == 0u) return 3u;

    /* 40bit，高位先传 */
    for (i = 0u; i < 5u; i++) {
        byte = 0u;
        for (j = 0u; j < 8u; j++) {
            if (Dht_WaitLevel(1u, DHT_BIT_TIMEOUT) == 0u) return 4u;  /* 50us 低结束 */
            Dht_DelayUs(DHT_SAMPLE_US);                                 /* 40us 采样点 */
            bit = (DHT_IDR & DHT_PIN) ? 1u : 0u;
            byte = (uint8_t)((byte << 1) | bit);
            /* 等下一位的低电平开始；最后一位后传感器会自己拉低再释放总线，不必等 */
            if ((i != 4u) || (j != 7u)) {
                if (Dht_WaitLevel(0u, DHT_BIT_TIMEOUT) == 0u) return 4u;
            }
        }
        data[i] = byte;
    }

    /* 校验字节 = 湿度高+湿度低+温度高+温度低 的低 8 位 */
    sum = (uint8_t)(data[0] + data[1] + data[2] + data[3]);
    if (sum != data[4]) {
        return 5u;
    }
    return 0u;
}

/* 数据解析并上报：湿度小数 1 位、温度小数 2 位(含 Bit7 符号位) */
static void Dht_Report(const uint8_t *d)
{
    int32_t humi10;
    int32_t temp100;
    uint8_t sign;
    uint8_t tdec;

    humi10 = (int32_t)(d[0] * 10u + d[1]);
    sign   = (uint8_t)((d[3] & 0x80u) != 0u);
    tdec   = (uint8_t)(d[3] & 0x7Fu);
    temp100 = (int32_t)(d[2] * 100u + tdec);
    if (sign != 0u) {
        temp100 = -temp100;
    }

    Uart_SendStr("Humi: ");
    Uart_SendFixed(humi10, 1u);
    Uart_SendStr(" %RH   Temp: ");
    Uart_SendFixed(temp100, 2u);
    Uart_SendStr(" C\r\n");
}

/* ------------------------------ 初始化 ------------------------------------ */
static void Board_Init(void)
{
    /* 1. 开时钟：GPIOA + GPIOE(DHT11) + USART1 */
    RCC_APB2ENR |= RCC_IOPAEN | DHT_RCC_EN | RCC_USART1EN;

    /* 2. PA9 复用推挽(TX)=0xB，PA10 上拉输入(RX)=0x8；
     *    只清 PA9/PA10 的 8 位，不碰 PA8 等其它引脚 */
    GPIOA_CRH &= ~(0xFFUL << 4);
    GPIOA_CRH |=  (0xBUL << 4) | (0x8UL << 8);
    GPIOA_ODR |=  (1UL << 10);

    /* 3. DHT11 数据脚：上电空闲态设为输入上拉，保证单总线为高 */
    Dht_ModeInputPullUp();

    /* 4. USART1：115200 8N1，只使能发送，不用接收中断 */
    USART1_CR1 = 0UL;
    USART1_CR2 = 0UL;
    USART1_CR3 = 0UL;
    USART1_BRR = (DHT_HCLK / DHT_BAUD);         /* 625 */
    USART1_CR1 = CR1_TE | CR1_UE;

    /* 5. SysTick：1ms 中断时基（内核异常，不需配 NVIC_ISER） */
    SYSTICK_CTRL = 0UL;
    SYSTICK_LOAD = SYST_RELOAD;
    SYSTICK_VAL  = 0UL;
    SYSTICK_CTRL = SYST_ENABLE | SYST_TICKINT | SYST_CLKSOURCE;

#if DHT_BANNER
    Uart_SendStr("DHT11 + USART1 Ready (PE6, 115200 8N1)\r\n");
    Uart_SendStr("Report every 2s after sensor init\r\n");
#endif
}

/* ------------------------------ 程序入口 ---------------------------------- */
int main(void)
{
    uint8_t data[5];
    uint8_t rc;
    uint32_t next;

    Board_Init();

    /* 说明书：上电后等待至少 2s 让 DHT11 完成初始化 */
    while (s_ms_ticks < DHT_INIT_WAIT_MS) { }

    next = s_ms_ticks;
    while (1) {
        if ((uint32_t)(s_ms_ticks - next) >= DHT_REPORT_MS) {
            next += DHT_REPORT_MS;
            rc = Dht_Read(data);
            if (rc == 0u) {
                Dht_Report(data);
            } else {
                Uart_SendStr("DHT11 ERR ");
                Uart_SendUint((uint32_t)rc);
                Uart_SendStr("\r\n");
            }
        }
    }
}

/* --------------------------- 中断服务函数 --------------------------------- */
void SysTick_Handler(void)
{
    (void)SYSTICK_CTRL;                 /* 读 CTRL 清 COUNTFLAG */
    s_ms_ticks++;
}
