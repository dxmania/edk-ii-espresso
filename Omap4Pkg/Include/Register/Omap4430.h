#ifndef OMAP4430_H_
#define OMAP4430_H_

#define OMAP4_L4_PER_BASE      0x48000000

// Cortex-A9 MPU subsystem private peripherals (PERIPHBASE)
#define OMAP4_MPU_PERIPH_BASE  0x48240000
#define OMAP4_MPU_GIC_CPU_BASE   (OMAP4_MPU_PERIPH_BASE + 0x0100)
#define OMAP4_MPU_GIC_DIST_BASE  (OMAP4_MPU_PERIPH_BASE + 0x1000)
#define OMAP4_PRM_BASE         0x4A306000
#define OMAP4_PRM_DEVICE_BASE  (OMAP4_PRM_BASE + 0x1B00)
#define OMAP4_PRM_RSTCTRL      (OMAP4_PRM_DEVICE_BASE + 0x0000)
#define OMAP4_PRM_RSTCTRL_GLOBAL_WARM_SW   0x00000001  // bit 0: RST_GLOBAL_WARM_SW
#define OMAP4_PRM_RSTCTRL_GLOBAL_COLD      0x00000002  // bit 1: RST_GLOBAL_COLD_SW
#define OMAP4_UART3_BASE       (OMAP4_L4_PER_BASE + 0x20000)
#define OMAP4_CONTROL_PADCONF_UART3_RX_TX  0x4A100144
#define OMAP4_CONTROL_PADCONF_MUX_MODE0   0x00000000
#define OMAP4_CONTROL_PADCONF_INPUT_EN    0x00000100
#define OMAP4_CONTROL_PADCONF_UART3_RX_MASK  0x00000107
#define OMAP4_CONTROL_PADCONF_UART3_TX_MASK  0x00070000

#define OMAP4_DMTIMER_TCLR       0x38
#define OMAP4_DMTIMER_TCRR       0x3C
#define OMAP4_DMTIMER_TLDR       0x40
// GPTIMER3-9/11 ("v2") register layout
#define OMAP4_DMTIMER_IRQSTATUS  0x28
#define OMAP4_DMTIMER_IRQENABLE_SET  0x2C
#define OMAP4_DMTIMER_TWPS       0x48
#define OMAP4_DMTIMER_IRQ_OVF    0x00000002
#define OMAP4_DMTIMER_IRQENABLE_CLR  0x30
#define OMAP4_DMTIMER_IRQ_ALL    0x00000007  // TCAR | OVF | MAT
#define OMAP4_DMTIMER_TCLR_AUTORELOAD  0x00000002
#define OMAP4_DMTIMER_TCLR_START 0x00000001
#define OMAP4_CM_CLKCTRL_IDLEST  0x00030000
#define OMAP4_CM_CLKCTRL_CLKSEL  0x01000000  // GPTIMER: 0 = SYS_CLK, 1 = 32 kHz
#define OMAP4_CM_CLKCTRL_MODULEMODE  0x00000003
#define OMAP4_CM_CLKCTRL_ENABLE  0x00000002
#define OMAP4_TIMER_INIT_POLL_LIMIT  1000000

#define OMAP4_CM_L4PER_UART3_CLKCTRL  0x4A009550
#define OMAP4_CM_CLKCTRL_MODULEMODE   0x00000003
#define OMAP4_CM_CLKCTRL_ENABLE       0x00000002

#define OMAP4_UART_THR         0x00
#define OMAP4_UART_IER         0x04
#define OMAP4_UART_FCR         0x08
#define OMAP4_UART_LCR         0x0C
#define OMAP4_UART_MCR         0x10
#define OMAP4_UART_LSR         0x14
#define OMAP4_UART_DLL         0x00
#define OMAP4_UART_DLH         0x04
#define OMAP4_UART_MDR1        0x20

#define OMAP4_LSR_THRE         0x20
#define OMAP4_LSR_DR           0x01
#define OMAP4_UART_MDR1_DISABLE  0x07
#define OMAP4_UART_LCR_DLAB      0x80
#define OMAP4_UART_LCR_STOP      0x04
#define OMAP4_UART_LCR_PARITY    0x08
#define OMAP4_UART_LCR_EVEN      0x10
#define OMAP4_UART_LCR_STICK     0x20
#define OMAP4_UART_FCR_CLEAR     0x07

#define OMAP4_UART3_CLOCK_HZ    48000000
#define OMAP4_UART_BAUD_RATE    115200
#define OMAP4_UART_DATA_BITS    8
#define OMAP4_UART_FIFO_DEPTH  64
#define OMAP4_UART_POLL_LIMIT   1000000

// Display controller (DSS DISPC), L4 view
#define OMAP4_DISPC_BASE                0x48041000
#define OMAP4_DISPC_CONTROL1            0x040
#define OMAP4_DISPC_GFX_BA0             0x080
#define OMAP4_DISPC_GFX_SIZE            0x08C
#define OMAP4_DISPC_GFX_ATTRIBUTES      0x0A0
#define OMAP4_DISPC_GFX_ROW_INC         0x0AC
#define OMAP4_DISPC_GFX_PIXEL_INC       0x0B0
#define OMAP4_DISPC_CONTROL2            0x238

#define OMAP4_DISPC_CONTROL_GO          0x00000020   // GOLCD / GOLCD2
#define OMAP4_DISPC_GFX_ENABLE          0x00000001
#define OMAP4_DISPC_GFX_FORMAT_SHIFT    1
#define OMAP4_DISPC_GFX_FORMAT_MASK     0x0000001E
#define OMAP4_DISPC_GFX_CHANNELOUT      0x00000100   // 1 = TV (DIGIT)
#define OMAP4_DISPC_GFX_CHANNELOUT2_SHIFT  30         // 0 = LCD, 1 = LCD2
#define OMAP4_DISPC_GFX_CHANNELOUT2_MASK   0xC0000000

#define OMAP4_DISPC_FORMAT_XRGB8888     0x8          // RGB24 unpacked in 32 bits
#define OMAP4_DISPC_FORMAT_ARGB8888     0xC

#define OMAP4_MMC1_BASE                 0x4809C000
#define OMAP4_CM_L3INIT_MMC1_CLKCTRL    0x4A009328
#define OMAP4_CM_MMC_CLKSEL_96M         BIT24        // functional clock 96 MHz

#define OMAP4_MMCHS_SYSCONFIG           0x110
#define   OMAP4_MMCHS_SYSCONFIG_SOFTRESET   BIT1
#define OMAP4_MMCHS_SYSSTATUS           0x114
#define   OMAP4_MMCHS_SYSSTATUS_RESETDONE   BIT0
#define OMAP4_MMCHS_CON                 0x12C
#define   OMAP4_MMCHS_CON_INIT              BIT1
#define   OMAP4_MMCHS_CON_DW8               BIT5
#define   OMAP4_MMCHS_CON_CDP               BIT7   // card detect polarity
#define OMAP4_MMCHS_BLK                 0x204
#define OMAP4_MMCHS_ARG                 0x208
#define OMAP4_MMCHS_CMD                 0x20C
#define   OMAP4_MMCHS_CMD_BCE               BIT1   // block count enable
#define   OMAP4_MMCHS_CMD_ACEN              BIT2   // auto CMD12
#define   OMAP4_MMCHS_CMD_DDIR_READ         BIT4
#define   OMAP4_MMCHS_CMD_MSBS              BIT5   // multi-block
#define   OMAP4_MMCHS_CMD_RSP_NONE          (0 << 16)
#define   OMAP4_MMCHS_CMD_RSP_136           (1 << 16)
#define   OMAP4_MMCHS_CMD_RSP_48            (2 << 16)
#define   OMAP4_MMCHS_CMD_RSP_48_BUSY       (3 << 16)
#define   OMAP4_MMCHS_CMD_CCCE              BIT19
#define   OMAP4_MMCHS_CMD_CICE              BIT20
#define   OMAP4_MMCHS_CMD_DP                BIT21
#define   OMAP4_MMCHS_CMD_INDX(Index)       ((UINT32)(Index) << 24)
#define OMAP4_MMCHS_RSP10               0x210
#define OMAP4_MMCHS_RSP32               0x214
#define OMAP4_MMCHS_RSP54               0x218
#define OMAP4_MMCHS_RSP76               0x21C
#define OMAP4_MMCHS_DATA                0x220
#define OMAP4_MMCHS_PSTATE              0x224
#define   OMAP4_MMCHS_PSTATE_CMDI           BIT0
#define   OMAP4_MMCHS_PSTATE_DATI           BIT1
#define OMAP4_MMCHS_HCTL                0x228
#define   OMAP4_MMCHS_HCTL_DTW_4BIT         BIT1
#define   OMAP4_MMCHS_HCTL_HSPE             BIT2
#define   OMAP4_MMCHS_HCTL_SDBP             BIT8
#define   OMAP4_MMCHS_HCTL_SDVS_MASK        (7 << 9)
#define   OMAP4_MMCHS_HCTL_SDVS_3V0         (6 << 9)
#define OMAP4_MMCHS_SYSCTL              0x22C
#define   OMAP4_MMCHS_SYSCTL_ICE            BIT0
#define   OMAP4_MMCHS_SYSCTL_ICS            BIT1
#define   OMAP4_MMCHS_SYSCTL_CEN            BIT2
#define   OMAP4_MMCHS_SYSCTL_CLKD_SHIFT     6
#define   OMAP4_MMCHS_SYSCTL_CLKD_MASK      (0x3FF << 6)
#define   OMAP4_MMCHS_SYSCTL_DTO_MAX        (0xE << 16)
#define   OMAP4_MMCHS_SYSCTL_DTO_MASK       (0xF << 16)
#define   OMAP4_MMCHS_SYSCTL_SRA            BIT24
#define   OMAP4_MMCHS_SYSCTL_SRC            BIT25
#define   OMAP4_MMCHS_SYSCTL_SRD            BIT26
#define OMAP4_MMCHS_STAT                0x230
#define   OMAP4_MMCHS_STAT_CC               BIT0
#define   OMAP4_MMCHS_STAT_TC               BIT1
#define   OMAP4_MMCHS_STAT_BWR              BIT4
#define   OMAP4_MMCHS_STAT_BRR              BIT5
#define   OMAP4_MMCHS_STAT_ERRI             BIT15
#define   OMAP4_MMCHS_STAT_CTO              BIT16
#define   OMAP4_MMCHS_STAT_DTO              BIT20
#define OMAP4_MMCHS_IE                  0x234
#define   OMAP4_MMCHS_IE_ALL                0x307F0033
#define OMAP4_MMCHS_ISE                 0x238
#define OMAP4_MMCHS_CAPA                0x240
#define   OMAP4_MMCHS_CAPA_VS30             BIT25
#define   OMAP4_MMCHS_CAPA_VS18             BIT26

#define OMAP4_CONTROL_PBIASLITE         0x4A100600
#define   OMAP4_PBIAS_MMC1_VMODE_3V         BIT21
#define   OMAP4_PBIAS_MMC1_PBIASLITE_PWRDNZ BIT22
#define   OMAP4_PBIAS_MMC1_PWRDNZ           BIT26
#define OMAP4_CONTROL_PADCONF_SDMMC1_CLK  0x4A1000E2  // then CMD, DAT0-3 (16-bit each)
#define OMAP4_SDMMC1_PAD_COUNT            6
#define OMAP4_PADCONF_M0_INPUT_PULLUP     0x0118
#define OMAP4_PADCONF_M0_INPUT_PULLDOWN   0x0108

#define OMAP4_GPIO2_BASE                0x48055000
#define OMAP4_CM_WKUP_GPIO1_CLKCTRL     0x4A307838
#define OMAP4_CM_L4PER_GPIO2_CLKCTRL    0x4A009460
#define OMAP4_CM_L4PER_GPIO3_CLKCTRL    0x4A009468
#define OMAP4_CM_L4PER_GPIO4_CLKCTRL    0x4A009470
#define OMAP4_CM_L4PER_GPIO5_CLKCTRL    0x4A009478
#define OMAP4_CM_L4PER_GPIO6_CLKCTRL    0x4A009480
#define OMAP4_CM_L4PER_I2C1_CLKCTRL     0x4A0094A0
#define OMAP4_CM_L4PER_I2C2_CLKCTRL     0x4A0094A8
#define OMAP4_CM_L4PER_I2C3_CLKCTRL     0x4A0094B0
#define OMAP4_CM_L4PER_I2C4_CLKCTRL     0x4A0094B8
#define OMAP4_CM_CLKCTRL_HW_AUTO        0x00000001
#define OMAP4_GPIO_OE                   0x134
#define OMAP4_GPIO_CLEARDATAOUT         0x190
#define OMAP4_GPIO_SETDATAOUT           0x194
#define OMAP4_PADCONF_M3_OUTPUT         0x0003
#define OMAP4_PADCONF_M3_INPUT          0x0103

#define OMAP4_I2C1_BASE                 0x48070000
#define OMAP4_I2C3_BASE                 0x48060000
#define OMAP4_I2C_SYSC                  0x10
#define   OMAP4_I2C_SYSC_SRST               BIT1
#define   OMAP4_I2C_SYSC_NO_IDLE            BIT3
#define OMAP4_I2C_IRQSTATUS_RAW         0x24
#define OMAP4_I2C_IRQSTATUS             0x28   // write 1 to clear
#define   OMAP4_I2C_STAT_AL                 BIT0   // arbitration lost
#define   OMAP4_I2C_STAT_NACK               BIT1
#define   OMAP4_I2C_STAT_ARDY               BIT2   // message done
#define   OMAP4_I2C_STAT_RRDY               BIT3
#define   OMAP4_I2C_STAT_XRDY               BIT4
#define   OMAP4_I2C_STAT_BB                 BIT12  // bus busy
#define OMAP4_I2C_IRQENABLE_CLR         0x30
#define OMAP4_I2C_SYSS                  0x90
#define   OMAP4_I2C_SYSS_RDONE              BIT0
#define OMAP4_I2C_BUF                   0x94
#define   OMAP4_I2C_BUF_TXFIFO_CLR          BIT6
#define   OMAP4_I2C_BUF_RXFIFO_CLR          BIT14
#define OMAP4_I2C_CNT                   0x98
#define OMAP4_I2C_DATA                  0x9C
#define OMAP4_I2C_CON                   0xA4
#define   OMAP4_I2C_CON_STT                 BIT0
#define   OMAP4_I2C_CON_STP                 BIT1
#define   OMAP4_I2C_CON_TRX                 BIT9
#define   OMAP4_I2C_CON_MST                 BIT10
#define   OMAP4_I2C_CON_EN                  BIT15
#define OMAP4_I2C_SA                    0xAC
#define OMAP4_I2C_PSC                   0xB0
#define OMAP4_I2C_SCLL                  0xB4
#define OMAP4_I2C_SCLH                  0xB8

#endif
