/* USER CODE BEGIN Header */

/* USER CODE END Header */

#include "main.h"
#include "cmsis_os.h"
#include "libjpeg.h"
#include "app_touchgfx.h"

/* USER CODE BEGIN Includes */
#include <string.h>
#include "pour.h"
/* USER CODE END Includes */

/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* USER CODE BEGIN PD */

#define REFRESH_COUNT        1835

#define SDRAM_TIMEOUT                            ((uint32_t)0xFFFF)
#define SDRAM_MODEREG_BURST_LENGTH_1             ((uint16_t)0x0000)
#define SDRAM_MODEREG_BURST_LENGTH_2             ((uint16_t)0x0001)
#define SDRAM_MODEREG_BURST_LENGTH_4             ((uint16_t)0x0002)
#define SDRAM_MODEREG_BURST_LENGTH_8             ((uint16_t)0x0004)
#define SDRAM_MODEREG_BURST_TYPE_SEQUENTIAL      ((uint16_t)0x0000)
#define SDRAM_MODEREG_BURST_TYPE_INTERLEAVED     ((uint16_t)0x0008)
#define SDRAM_MODEREG_CAS_LATENCY_2              ((uint16_t)0x0020)
#define SDRAM_MODEREG_CAS_LATENCY_3              ((uint16_t)0x0030)
#define SDRAM_MODEREG_OPERATING_MODE_STANDARD    ((uint16_t)0x0000)
#define SDRAM_MODEREG_WRITEBURST_MODE_PROGRAMMED ((uint16_t)0x0000)
#define SDRAM_MODEREG_WRITEBURST_MODE_SINGLE     ((uint16_t)0x0200)

#define FLASH_READ_JEDEC_ID				0x9F
#define FLASH_FAST_READ_QUAD_IO		 	0xEB
#define FLASH_REVC03_MANUFACTURER_ID	0xEF
#define FLASH_N25Q128A_DUMMY_CYCLES		0x0A
#define FLASH_W25Q128J_DUMMY_CYCLES		0x06

#define HX711_SCALE   83.5f

#define BOTTLE_COUNT      4
#define BOTTLE_NAME_MAX   16
#define BLE_LINE_MAX      40
#define BLE_TX_MAX        128
#define BOTTLE_VOLUME_MAX 2000

#define MIX_TIME_MAX      300

#define NAMES_FLASH_ADDR    0x080C0000u
#define NAMES_FLASH_SIZE    0x40000u
#define NAMES_FLASH_SECTOR  FLASH_SECTOR_7
#define NAMES_MAGIC         0x424F5432u
#define NAMES_SAVE_DELAY_MS 2000u

/* USER CODE END PD */

/* USER CODE BEGIN PM */

/* USER CODE END PM */

CRC_HandleTypeDef hcrc;

DMA2D_HandleTypeDef hdma2d;

I2C_HandleTypeDef hi2c3;

LTDC_HandleTypeDef hltdc;

QSPI_HandleTypeDef hqspi;

SDRAM_HandleTypeDef hsdram1;

osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

osThreadId_t TouchGFXTaskHandle;
const osThreadAttr_t TouchGFXTask_attributes = {
  .name = "TouchGFXTask",
  .stack_size = 4096 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

osThreadId_t videoTaskHandle;
const osThreadAttr_t videoTask_attributes = {
  .name = "videoTask",
  .stack_size = 1000 * 4,
  .priority = (osPriority_t) osPriorityLow,
};
/* USER CODE BEGIN PV */
static FMC_SDRAM_CommandTypeDef Command;

UART_HandleTypeDef huart6;
uint8_t ble_rx_data = 0;

static uint8_t ble_prefix_seen = 0;

static char ble_line[BLE_LINE_MAX + 1];
static uint8_t ble_line_len = 0;
static uint8_t ble_line_active = 0;
static uint8_t ble_line_overflow = 0;

static char ble_tx_buf[BLE_TX_MAX];

static char ble_reply[BLE_TX_MAX];

static char bottleName[BOTTLE_COUNT][BOTTLE_NAME_MAX + 1] = {

  "null", "null", "null", "null"

};

static uint16_t bottleVolume[BOTTLE_COUNT] = { 0, 0, 0, 0 };

static volatile uint8_t bottleNamesVersion = 0;

static volatile uint8_t bottleNamesDirty = 0;
static volatile uint32_t bottleNamesChangedTick = 0;

typedef struct
{
    char names[BOTTLE_COUNT][BOTTLE_NAME_MAX + 1];
    uint16_t volume[BOTTLE_COUNT];
    uint32_t magic;
} BottleNamesRecord;

_Static_assert(sizeof(BottleNamesRecord) % 4 == 0, "rekord programowany slowami 32-bit");

#define NAMES_SLOT_COUNT  (NAMES_FLASH_SIZE / sizeof(BottleNamesRecord))

static uint32_t namesNextSlot = 0;

/* USER CODE END PV */

void SystemClock_Config(void);
static void MPU_Config(void);
static void MX_GPIO_Init(void);
static void MX_CRC_Init(void);
static void MX_DMA2D_Init(void);
static void MX_FMC_Init(void);
static void MX_I2C3_Init(void);
static void MX_LTDC_Init(void);
static void MX_QUADSPI_Init(void);
void StartDefaultTask(void *argument);
extern void TouchGFX_Task(void *argument);
extern void videoTaskFunc(void *argument);

/* USER CODE BEGIN PFP */
void GetManufacturerId (uint8_t *manufacturer_id);
void EnableMemoryMappedMode(uint8_t manufacturer_id);
static void MX_USART6_UART_Init(void);
static void BottleNames_Load(void);

/* USER CODE END PFP */

/* USER CODE BEGIN 0 */
int32_t waga_surowa = 0;
int32_t waga_gramy  = 0;
static int32_t hx711_offset = 0;

int32_t HX711_Read(void) {
    uint32_t count = 0;

    uint32_t timeout = HAL_GetTick() + 200;
    while(HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_4) == GPIO_PIN_SET) {
        if (HAL_GetTick() > timeout) {
            return hx711_offset;
        }
        osDelay(1);
    }
    for(int i = 0; i < 24; i++) {
        HAL_GPIO_WritePin(GPIOG, GPIO_PIN_7, GPIO_PIN_SET);
        for(volatile int j=0; j<50; j++);
        count = count << 1;
        HAL_GPIO_WritePin(GPIOG, GPIO_PIN_7, GPIO_PIN_RESET);
        for(volatile int j=0; j<50; j++);
        if(HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_4) == GPIO_PIN_SET) count++;
    }
    HAL_GPIO_WritePin(GPIOG, GPIO_PIN_7, GPIO_PIN_SET);
    for(volatile int j=0; j<50; j++);
    HAL_GPIO_WritePin(GPIOG, GPIO_PIN_7, GPIO_PIN_RESET);
    if (count & 0x800000) count |= 0xFF000000;
    return (int32_t)count;
}

int32_t HX711_ReadAverage(uint8_t times) {
    int64_t sum = 0;
    for (uint8_t i = 0; i < times; i++) {
        sum += HX711_Read();
        osDelay(5);
    }
    return (int32_t)(sum / times);
}

/* USER CODE END 0 */

int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  MPU_Config();

  SCB_EnableICache();

  SCB_EnableDCache();

  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  MX_GPIO_Init();
  MX_CRC_Init();
  MX_DMA2D_Init();
  MX_FMC_Init();
  MX_I2C3_Init();
  MX_LTDC_Init();
  MX_QUADSPI_Init();
  MX_LIBJPEG_Init();
  MX_TouchGFX_Init();

  MX_TouchGFX_PreOSInit();
  /* USER CODE BEGIN 2 */
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOG_CLK_ENABLE();

  GPIO_InitTypeDef GPIO_InitStruct = {0};
  GPIO_InitStruct.Pin = GPIO_PIN_4;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = GPIO_PIN_7;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOG, &GPIO_InitStruct);

__HAL_RCC_GPIOI_CLK_ENABLE();

GPIO_InitStruct.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 ;
GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
GPIO_InitStruct.Pull = GPIO_PULLUP;
HAL_GPIO_Init(GPIOI, &GPIO_InitStruct);

HAL_GPIO_WritePin(GPIOI, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3, GPIO_PIN_SET);

Mixer_Init();

BottleNames_Load();
MX_USART6_UART_Init();
  HAL_UART_Receive_IT(&huart6, &ble_rx_data, 1);
/* USER CODE END 2 */

  osKernelInitialize();

  /* USER CODE BEGIN RTOS_MUTEX */

  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */

  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */

  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */

  /* USER CODE END RTOS_QUEUES */

  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  TouchGFXTaskHandle = osThreadNew(TouchGFX_Task, NULL, &TouchGFXTask_attributes);

  videoTaskHandle = osThreadNew(videoTaskFunc, NULL, &videoTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  Pour_Init();
  Mixer_TaskInit();
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */

  /* USER CODE END RTOS_EVENTS */

  osKernelStart();

  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 25;
  RCC_OscInitStruct.PLL.PLLN = 432;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  if (HAL_PWREx_EnableOverDrive() != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_7) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_CRC_Init(void)
{

  /* USER CODE BEGIN CRC_Init 0 */

  /* USER CODE END CRC_Init 0 */

  /* USER CODE BEGIN CRC_Init 1 */

  /* USER CODE END CRC_Init 1 */
  hcrc.Instance = CRC;
  hcrc.Init.DefaultPolynomialUse = DEFAULT_POLYNOMIAL_ENABLE;
  hcrc.Init.DefaultInitValueUse = DEFAULT_INIT_VALUE_ENABLE;
  hcrc.Init.InputDataInversionMode = CRC_INPUTDATA_INVERSION_NONE;
  hcrc.Init.OutputDataInversionMode = CRC_OUTPUTDATA_INVERSION_DISABLE;
  hcrc.InputDataFormat = CRC_INPUTDATA_FORMAT_BYTES;
  if (HAL_CRC_Init(&hcrc) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN CRC_Init 2 */

  /* USER CODE END CRC_Init 2 */

}

static void MX_DMA2D_Init(void)
{

  /* USER CODE BEGIN DMA2D_Init 0 */

  /* USER CODE END DMA2D_Init 0 */

  /* USER CODE BEGIN DMA2D_Init 1 */

  /* USER CODE END DMA2D_Init 1 */
  hdma2d.Instance = DMA2D;
  hdma2d.Init.Mode = DMA2D_M2M;
  hdma2d.Init.ColorMode = DMA2D_OUTPUT_ARGB8888;
  hdma2d.Init.OutputOffset = 0;
  hdma2d.LayerCfg[1].InputOffset = 0;
  hdma2d.LayerCfg[1].InputColorMode = DMA2D_INPUT_ARGB8888;
  hdma2d.LayerCfg[1].AlphaMode = DMA2D_NO_MODIF_ALPHA;
  hdma2d.LayerCfg[1].InputAlpha = 0;
  if (HAL_DMA2D_Init(&hdma2d) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_DMA2D_ConfigLayer(&hdma2d, 1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN DMA2D_Init 2 */

  /* USER CODE END DMA2D_Init 2 */

}

static void MX_I2C3_Init(void)
{

  /* USER CODE BEGIN I2C3_Init 0 */
  HAL_Delay(100);
  /* USER CODE END I2C3_Init 0 */

  /* USER CODE BEGIN I2C3_Init 1 */

  /* USER CODE END I2C3_Init 1 */
  hi2c3.Instance = I2C3;
  hi2c3.Init.Timing = 0x20404768;
  hi2c3.Init.OwnAddress1 = 0;
  hi2c3.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c3.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c3.Init.OwnAddress2 = 0;
  hi2c3.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
  hi2c3.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c3.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c3) != HAL_OK)
  {
    Error_Handler();
  }

  if (HAL_I2CEx_ConfigAnalogFilter(&hi2c3, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
  {
    Error_Handler();
  }

  if (HAL_I2CEx_ConfigDigitalFilter(&hi2c3, 0) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C3_Init 2 */

  /* USER CODE END I2C3_Init 2 */

}

static void MX_LTDC_Init(void)
{

  /* USER CODE BEGIN LTDC_Init 0 */

  /* USER CODE END LTDC_Init 0 */

  LTDC_LayerCfgTypeDef pLayerCfg = {0};

  /* USER CODE BEGIN LTDC_Init 1 */

  /* USER CODE END LTDC_Init 1 */
  hltdc.Instance = LTDC;
  hltdc.Init.HSPolarity = LTDC_HSPOLARITY_AL;
  hltdc.Init.VSPolarity = LTDC_VSPOLARITY_AL;
  hltdc.Init.DEPolarity = LTDC_DEPOLARITY_AL;
  hltdc.Init.PCPolarity = LTDC_PCPOLARITY_IPC;
  hltdc.Init.HorizontalSync = 40;
  hltdc.Init.VerticalSync = 9;
  hltdc.Init.AccumulatedHBP = 53;
  hltdc.Init.AccumulatedVBP = 11;
  hltdc.Init.AccumulatedActiveW = 533;
  hltdc.Init.AccumulatedActiveH = 283;
  hltdc.Init.TotalWidth = 565;
  hltdc.Init.TotalHeigh = 285;
  hltdc.Init.Backcolor.Blue = 0;
  hltdc.Init.Backcolor.Green = 0;
  hltdc.Init.Backcolor.Red = 0;
  if (HAL_LTDC_Init(&hltdc) != HAL_OK)
  {
    Error_Handler();
  }
  pLayerCfg.WindowX0 = 0;
  pLayerCfg.WindowX1 = 480;
  pLayerCfg.WindowY0 = 0;
  pLayerCfg.WindowY1 = 272;
  pLayerCfg.PixelFormat = LTDC_PIXEL_FORMAT_RGB565;
  pLayerCfg.Alpha = 255;
  pLayerCfg.Alpha0 = 0;
  pLayerCfg.BlendingFactor1 = LTDC_BLENDING_FACTOR1_CA;
  pLayerCfg.BlendingFactor2 = LTDC_BLENDING_FACTOR2_CA;
  pLayerCfg.FBStartAdress = 0xC0000000;
  pLayerCfg.ImageWidth = 480;
  pLayerCfg.ImageHeight = 272;
  pLayerCfg.Backcolor.Blue = 0;
  pLayerCfg.Backcolor.Green = 0;
  pLayerCfg.Backcolor.Red = 0;
  if (HAL_LTDC_ConfigLayer(&hltdc, &pLayerCfg, 0) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN LTDC_Init 2 */

  /* USER CODE END LTDC_Init 2 */

}

static void MX_QUADSPI_Init(void)
{

  /* USER CODE BEGIN QUADSPI_Init 0 */

  /* USER CODE END QUADSPI_Init 0 */

  /* USER CODE BEGIN QUADSPI_Init 1 */

  /* USER CODE END QUADSPI_Init 1 */

  hqspi.Instance = QUADSPI;
  hqspi.Init.ClockPrescaler = 1;
  hqspi.Init.FifoThreshold = 4;
  hqspi.Init.SampleShifting = QSPI_SAMPLE_SHIFTING_HALFCYCLE;
  hqspi.Init.FlashSize = 24;
  hqspi.Init.ChipSelectHighTime = QSPI_CS_HIGH_TIME_6_CYCLE;
  hqspi.Init.ClockMode = QSPI_CLOCK_MODE_0;
  hqspi.Init.FlashID = QSPI_FLASH_ID_1;
  hqspi.Init.DualFlash = QSPI_DUALFLASH_DISABLE;
  if (HAL_QSPI_Init(&hqspi) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN QUADSPI_Init 2 */
  uint8_t manufacturer_id;
  GetManufacturerId (&manufacturer_id);
  EnableMemoryMappedMode(manufacturer_id);
  HAL_NVIC_DisableIRQ(QUADSPI_IRQn);
  /* USER CODE END QUADSPI_Init 2 */

}

static void MX_FMC_Init(void)
{

  /* USER CODE BEGIN FMC_Init 0 */

  /* USER CODE END FMC_Init 0 */

  FMC_SDRAM_TimingTypeDef SdramTiming = {0};

  /* USER CODE BEGIN FMC_Init 1 */

  /* USER CODE END FMC_Init 1 */

  hsdram1.Instance = FMC_SDRAM_DEVICE;

  hsdram1.Init.SDBank = FMC_SDRAM_BANK1;
  hsdram1.Init.ColumnBitsNumber = FMC_SDRAM_COLUMN_BITS_NUM_8;
  hsdram1.Init.RowBitsNumber = FMC_SDRAM_ROW_BITS_NUM_12;
  hsdram1.Init.MemoryDataWidth = FMC_SDRAM_MEM_BUS_WIDTH_16;
  hsdram1.Init.InternalBankNumber = FMC_SDRAM_INTERN_BANKS_NUM_4;
  hsdram1.Init.CASLatency = FMC_SDRAM_CAS_LATENCY_3;
  hsdram1.Init.WriteProtection = FMC_SDRAM_WRITE_PROTECTION_DISABLE;
  hsdram1.Init.SDClockPeriod = FMC_SDRAM_CLOCK_PERIOD_2;
  hsdram1.Init.ReadBurst = FMC_SDRAM_RBURST_ENABLE;
  hsdram1.Init.ReadPipeDelay = FMC_SDRAM_RPIPE_DELAY_0;

  SdramTiming.LoadToActiveDelay = 2;
  SdramTiming.ExitSelfRefreshDelay = 7;
  SdramTiming.SelfRefreshTime = 4;
  SdramTiming.RowCycleDelay = 7;
  SdramTiming.WriteRecoveryTime = 3;
  SdramTiming.RPDelay = 2;
  SdramTiming.RCDDelay = 2;

  if (HAL_SDRAM_Init(&hsdram1, &SdramTiming) != HAL_OK)
  {
    Error_Handler( );
  }

  /* USER CODE BEGIN FMC_Init 2 */
  __IO uint32_t tmpmrd = 0;

    Command.CommandMode            = FMC_SDRAM_CMD_CLK_ENABLE;
    Command.CommandTarget          =  FMC_SDRAM_CMD_TARGET_BANK1;
    Command.AutoRefreshNumber      = 1;
    Command.ModeRegisterDefinition = 0;

    HAL_SDRAM_SendCommand(&hsdram1, &Command, SDRAM_TIMEOUT);

    HAL_Delay(1);

    Command.CommandMode            = FMC_SDRAM_CMD_PALL;
    Command.CommandTarget          = FMC_SDRAM_CMD_TARGET_BANK1;
    Command.AutoRefreshNumber      = 1;
    Command.ModeRegisterDefinition = 0;

    HAL_SDRAM_SendCommand(&hsdram1, &Command, SDRAM_TIMEOUT);

    Command.CommandMode            = FMC_SDRAM_CMD_AUTOREFRESH_MODE;
    Command.CommandTarget          = FMC_SDRAM_CMD_TARGET_BANK1;
    Command.AutoRefreshNumber      = 8;
    Command.ModeRegisterDefinition = 0;

    HAL_SDRAM_SendCommand(&hsdram1, &Command, SDRAM_TIMEOUT);

    tmpmrd = (uint32_t)SDRAM_MODEREG_BURST_LENGTH_1 | \
             SDRAM_MODEREG_BURST_TYPE_SEQUENTIAL    | \
             SDRAM_MODEREG_CAS_LATENCY_3            | \
             SDRAM_MODEREG_OPERATING_MODE_STANDARD  | \
             SDRAM_MODEREG_WRITEBURST_MODE_SINGLE;

    Command.CommandMode            = FMC_SDRAM_CMD_LOAD_MODE;
    Command.CommandTarget          = FMC_SDRAM_CMD_TARGET_BANK1;
    Command.AutoRefreshNumber      = 1;
    Command.ModeRegisterDefinition = tmpmrd;

    HAL_SDRAM_SendCommand(&hsdram1, &Command, SDRAM_TIMEOUT);

    HAL_SDRAM_ProgramRefreshRate(&hsdram1, REFRESH_COUNT);

    FMC_Bank1->BTCR[0] = 0x000030D2;
  /* USER CODE END FMC_Init 2 */
}

static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */
  /* USER CODE END MX_GPIO_Init_1 */

  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOG_CLK_ENABLE();
  __HAL_RCC_GPIOJ_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOK_CLK_ENABLE();
  __HAL_RCC_GPIOI_CLK_ENABLE();
  __HAL_RCC_GPIOF_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();

  HAL_GPIO_WritePin(VSYNC_FREQ_GPIO_Port, VSYNC_FREQ_Pin, GPIO_PIN_RESET);

  HAL_GPIO_WritePin(GPIOI, GPIO_PIN_3|GPIO_PIN_2|GPIO_PIN_1|LCD_DISP_Pin
                          |GPIO_PIN_0, GPIO_PIN_SET);

  HAL_GPIO_WritePin(LCD_BL_CTRL_GPIO_Port, LCD_BL_CTRL_Pin, GPIO_PIN_SET);

  HAL_GPIO_WritePin(GPIOC, FRAME_RATE_Pin|RENDER_TIME_Pin, GPIO_PIN_RESET);

  HAL_GPIO_WritePin(MCU_ACTIVE_GPIO_Port, MCU_ACTIVE_Pin, GPIO_PIN_RESET);

  GPIO_InitStruct.Pin = VSYNC_FREQ_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(VSYNC_FREQ_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = GPIO_PIN_3|GPIO_PIN_2|GPIO_PIN_1|LCD_DISP_Pin
                          |GPIO_PIN_0;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOI, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = LCD_BL_CTRL_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LCD_BL_CTRL_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = FRAME_RATE_Pin|RENDER_TIME_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = MCU_ACTIVE_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(MCU_ACTIVE_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */
  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

void SetValveState(uint8_t valve_id, uint8_t state){
  GPIO_TypeDef* port = GPIOI;
  uint16_t pin = GPIO_PIN_0;

  if(valve_id==1){
    port=GPIOI;
    pin=GPIO_PIN_0;

  }

  else if(valve_id==2){
    port=GPIOI;
    pin=GPIO_PIN_1;
  }

  else if(valve_id==3){
    port=GPIOI;
    pin=GPIO_PIN_2;
  }

  else if(valve_id==4){
    port=GPIOI;
    pin=GPIO_PIN_3;
  }
  else{
    return;
  }

  if(state==1){
    HAL_GPIO_WritePin(port,pin,GPIO_PIN_RESET);
  }
  else{
    HAL_GPIO_WritePin(port,pin,GPIO_PIN_SET);

  }
}

#define MIXER_STEP_FREQ_HZ  2400u

void Mixer_Init(void){
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_TIM12_CLK_ENABLE();

  GPIO_InitTypeDef GPIO_InitStruct = {0};

  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_15, GPIO_PIN_RESET);
  GPIO_InitStruct.Pin = GPIO_PIN_15;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = GPIO_PIN_14;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  GPIO_InitStruct.Alternate = GPIO_AF9_TIM12;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  TIM12->PSC   = 108u - 1u;
  TIM12->ARR   = 1000000u / MIXER_STEP_FREQ_HZ - 1u;
  TIM12->CCR1  = 0;
  TIM12->CCMR1 = TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1M_1 | TIM_CCMR1_OC1PE;
  TIM12->CCER  = TIM_CCER_CC1E;
  TIM12->EGR   = TIM_EGR_UG;
  TIM12->CR1   = TIM_CR1_ARPE | TIM_CR1_CEN;
}

void SetMixerState(uint8_t state){
  TIM12->CCR1 = state ? (TIM12->ARR + 1u) / 2u : 0u;
}

void SetMixerDirection(uint8_t dir){
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_15, dir ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

#define MIXER_DIR_DOWN      1u
#define MIXER_DIR_UP        0u
#define MIXER_MOVE_MS       5000u
#define MIXER_POUR_BOTTLE   1u
#define MIXER_POUR_MS       5000u
#define MIXER_START_FLAG    0x01u

static osThreadId_t mixerTaskHandle;
static const osThreadAttr_t mixerTask_attributes = {
  .name = "mixerTask",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
static volatile uint8_t mixerBusy = 0;

static void MixerMove(uint8_t dir){
  SetMixerDirection(dir);
  osDelay(1);
  SetMixerState(1);
  osDelay(MIXER_MOVE_MS);
  SetMixerState(0);
}

static void MixerTask(void *argument){
  (void)argument;
  for(;;){
    osThreadFlagsWait(MIXER_START_FLAG, osFlagsWaitAny, osWaitForever);

    MixerMove(MIXER_DIR_DOWN);

    if (Pour_StartBottleMs(MIXER_POUR_BOTTLE, MIXER_POUR_MS)){
      while (Pour_IsBusy()){
        osDelay(10);
      }
    }

    MixerMove(MIXER_DIR_UP);
    mixerBusy = 0;
  }
}

void Mixer_TaskInit(void){
  mixerTaskHandle = osThreadNew(MixerTask, NULL, &mixerTask_attributes);
}

uint8_t Mixer_StartSequence(void){
  if (mixerBusy){
    return 0;
  }
  mixerBusy = 1;
  osThreadFlagsSet(mixerTaskHandle, MIXER_START_FLAG);
  return 1;
}

uint8_t Mixer_IsBusy(void){
  return mixerBusy;
}

void GetManufacturerId (uint8_t *manufacturer_id)
{
  QSPI_CommandTypeDef s_command_id;

  s_command_id.InstructionMode   = QSPI_INSTRUCTION_1_LINE;
  s_command_id.Instruction       = FLASH_READ_JEDEC_ID;
  s_command_id.AddressMode       = QSPI_ADDRESS_NONE;
  s_command_id.AlternateByteMode = QSPI_ALTERNATE_BYTES_NONE;
  s_command_id.DataMode          = QSPI_DATA_1_LINE;
  s_command_id.DummyCycles       = 0;
  s_command_id.NbData            = 1;
  s_command_id.DdrMode           = QSPI_DDR_MODE_DISABLE;
  s_command_id.DdrHoldHalfCycle  = QSPI_DDR_HHC_ANALOG_DELAY;
  s_command_id.SIOOMode          = QSPI_SIOO_INST_EVERY_CMD;

  if (HAL_QSPI_Command(&hqspi, &s_command_id, HAL_QPSI_TIMEOUT_DEFAULT_VALUE) != HAL_OK)
  {
	  Error_Handler();
  }

  if (HAL_QSPI_Receive(&hqspi, manufacturer_id, HAL_QPSI_TIMEOUT_DEFAULT_VALUE) != HAL_OK)
  {
	  Error_Handler();
  }
}

void EnableMemoryMappedMode(uint8_t manufacturer_id)
{
  QSPI_CommandTypeDef      s_command;
  QSPI_MemoryMappedTypeDef s_mem_mapped_cfg;

  s_command.InstructionMode   = QSPI_INSTRUCTION_1_LINE;
  s_command.Instruction       = FLASH_FAST_READ_QUAD_IO;
  s_command.AddressMode       = QSPI_ADDRESS_4_LINES;
  s_command.AddressSize       = QSPI_ADDRESS_24_BITS;
  s_command.AlternateByteMode = QSPI_ALTERNATE_BYTES_NONE;
  s_command.DataMode          = QSPI_DATA_4_LINES;

  s_command.DummyCycles       = manufacturer_id == FLASH_REVC03_MANUFACTURER_ID ? FLASH_W25Q128J_DUMMY_CYCLES : FLASH_N25Q128A_DUMMY_CYCLES;

  s_command.DdrMode           = QSPI_DDR_MODE_DISABLE;
  s_command.DdrHoldHalfCycle  = QSPI_DDR_HHC_ANALOG_DELAY;
  s_command.SIOOMode          = QSPI_SIOO_INST_EVERY_CMD;

  s_mem_mapped_cfg.TimeOutActivation = QSPI_TIMEOUT_COUNTER_DISABLE;
  s_mem_mapped_cfg.TimeOutPeriod     = 0;

  if (HAL_QSPI_MemoryMapped(&hqspi, &s_command, &s_mem_mapped_cfg) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_USART6_UART_Init(void)
{
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_USART6_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = GPIO_PIN_6 | GPIO_PIN_7;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF8_USART6;
    HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

    huart6.Instance = USART6;
    huart6.Init.BaudRate = 9600;
    huart6.Init.WordLength = UART_WORDLENGTH_8B;
    huart6.Init.StopBits = UART_STOPBITS_1;
    huart6.Init.Parity = UART_PARITY_NONE;
    huart6.Init.Mode = UART_MODE_TX_RX;
    huart6.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart6.Init.OverSampling = UART_OVERSAMPLING_16;
    huart6.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
    huart6.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
    if (HAL_UART_Init(&huart6) != HAL_OK)
    {
        Error_Handler();
    }

    HAL_NVIC_SetPriority(USART6_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(USART6_IRQn);
}

static void BLE_Send(const char *text)
{
    if (huart6.gState != HAL_UART_STATE_READY)
    {
        return;
    }
    size_t len = strlen(text);
    if (len > sizeof(ble_tx_buf))
    {
        len = sizeof(ble_tx_buf);
    }
    memcpy(ble_tx_buf, text, len);
    HAL_UART_Transmit_IT(&huart6, (uint8_t *)ble_tx_buf, (uint16_t)len);
}

static uint8_t IsValidBottleName(const char *name)
{
    size_t len = strlen(name);
    if (len == 0 || len > BOTTLE_NAME_MAX)
    {
        return 0;
    }
    for (size_t i = 0; i < len; i++)
    {
        char ch = name[i];
        if (ch < 0x20 || ch > 0x7E || ch == ',' || ch == '$' || ch == '#')
        {
            return 0;
        }
    }
    return 1;
}

static size_t AppendBottleLine(size_t n, const char *prefix, uint8_t idx, uint8_t withVolume)
{
    size_t len = strlen(prefix);
    memcpy(&ble_reply[n], prefix, len);   n += len;
    ble_reply[n++] = (char)('1' + idx);
    ble_reply[n++] = ',';
    len = strlen(bottleName[idx]);
    memcpy(&ble_reply[n], bottleName[idx], len);   n += len;

    if (withVolume)
    {
        char digits[5];
        uint8_t count = 0;
        uint16_t value = bottleVolume[idx];
        do
        {
            digits[count++] = (char)('0' + value % 10);
            value /= 10;
        } while (value > 0);

        ble_reply[n++] = ',';
        while (count > 0)
        {
            ble_reply[n++] = digits[--count];
        }
    }

    ble_reply[n++] = '\n';
    ble_reply[n] = '\0';
    return n;
}

static int32_t ParseVolume(const char *text)
{
    size_t len = strlen(text);
    if (len == 0 || len > 4)
    {
        return -1;
    }
    int32_t value = 0;
    for (size_t i = 0; i < len; i++)
    {
        if (text[i] < '0' || text[i] > '9')
        {
            return -1;
        }
        value = value * 10 + (text[i] - '0');
    }
    return (value <= BOTTLE_VOLUME_MAX) ? value : -1;
}

static uint8_t ParseMix(const char *text, uint8_t *bottles, uint16_t *times)
{
    const char *p = text;
    uint8_t count = 0;

    while (1)
    {
        if (count >= POUR_STEP_MAX)
        {
            return 0;
        }
        if (p[0] < '1' || p[0] > ('0' + BOTTLE_COUNT) || p[1] != ':')
        {
            return 0;
        }
        bottles[count] = (uint8_t)(p[0] - '0');
        p += 2;

        uint16_t value = 0;
        uint8_t digits = 0;
        while (*p >= '0' && *p <= '9')
        {
            if (++digits > 3)
            {
                return 0;
            }
            value = (uint16_t)(value * 10 + (*p - '0'));
            p++;
        }
        if (value == 0 || value > MIX_TIME_MAX)
        {
            return 0;
        }
        times[count++] = value;

        if (*p == '\0')
        {
            return count;
        }
        if (*p != ',')
        {
            return 0;
        }
        p++;
    }
}

static void BLE_HandleLine(void)
{
    if (ble_line_overflow)
    {
        BLE_Send("$ERR,LEN\n");
        return;
    }

    if (strcmp(ble_line, "GET") == 0)
    {
        size_t n = 0;
        for (uint8_t i = 0; i < BOTTLE_COUNT; i++)
        {
            n = AppendBottleLine(n, "$B,", i, 1);
        }
        memcpy(&ble_reply[n], "$END\n", 6);
        BLE_Send(ble_reply);
        return;
    }

    if (strncmp(ble_line, "GET,", 4) == 0)
    {
        char id = ble_line[4];
        if (id < '1' || id > ('0' + BOTTLE_COUNT) || ble_line[5] != '\0')
        {
            BLE_Send("$ERR,ID\n");
            return;
        }
        AppendBottleLine(0, "$B,", (uint8_t)(id - '1'), 1);
        BLE_Send(ble_reply);
        return;
    }

    if (strcmp(ble_line, "RST") == 0)
    {
        for (uint8_t i = 0; i < BOTTLE_COUNT; i++)
        {
            strcpy(bottleName[i], "null");
            bottleVolume[i] = 0;
        }
        bottleNamesVersion++;
        bottleNamesChangedTick = HAL_GetTick();
        bottleNamesDirty = 1;

        BLE_Send("$OK,RST\n");
        return;
    }

    if (strncmp(ble_line, "MIX,", 4) == 0)
    {
        uint8_t bottles[POUR_STEP_MAX];
        uint16_t times[POUR_STEP_MAX];
        uint8_t count = ParseMix(&ble_line[4], bottles, times);
        if (count == 0)
        {
            BLE_Send("$ERR,MIX\n");
            return;
        }
        if (!Pour_StartMix(bottles, times, count))
        {
            BLE_Send("$ERR,BUSY\n");
            return;
        }
        BLE_Send("$OK,MIX\n");
        return;
    }

    if (strncmp(ble_line, "SET,", 4) != 0)
    {
        BLE_Send("$ERR,CMD\n");
        return;
    }

    char id = ble_line[4];
    char sep = ble_line[5];
    if (id < '1' || id > ('0' + BOTTLE_COUNT) || (sep != ',' && sep != '\0'))
    {
        BLE_Send("$ERR,ID\n");
        return;
    }

    char *name = (sep == ',') ? &ble_line[6] : "";

    int32_t volume = -1;
    char *comma = strchr(name, ',');
    if (comma != NULL)
    {
        *comma = '\0';
        volume = ParseVolume(comma + 1);
        if (volume < 0)
        {
            BLE_Send("$ERR,VOL\n");
            return;
        }
    }

    if (!IsValidBottleName(name))
    {
        BLE_Send("$ERR,NAME\n");
        return;
    }

    uint8_t idx = (uint8_t)(id - '1');
    strcpy(bottleName[idx], name);
    if (volume >= 0)
    {
        bottleVolume[idx] = (uint16_t)volume;
    }
    bottleNamesVersion++;
    bottleNamesChangedTick = HAL_GetTick();
    bottleNamesDirty = 1;

    AppendBottleLine(0, "$OK,", idx, 1);
    BLE_Send(ble_reply);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART6)
    {
        uint8_t c = ble_rx_data;

        if (c == '#')
        {
            ble_line_active = 0;
            ble_prefix_seen = 1;
        }
        else if (c == '$')
        {
            ble_prefix_seen = 0;
            ble_line_active = 1;
            ble_line_len = 0;
            ble_line_overflow = 0;
        }
        else if (ble_line_active)
        {
            if (c == '\n')
            {
                ble_line_active = 0;
                ble_line[ble_line_len] = '\0';
                BLE_HandleLine();
            }
            else if (c != '\r')
            {
                if (ble_line_len < BLE_LINE_MAX)
                {
                    ble_line[ble_line_len++] = (char)c;
                }
                else
                {
                    ble_line_overflow = 1;
                }
            }
        }
        else if (ble_prefix_seen)
        {
            ble_prefix_seen = 0;

            switch (c)
            {
                case '1':
                case '2':
                case '3':
                case '4':
                    Pour_StartBottle((uint8_t)(c - '0'));
                    break;
                case 'A':
                case 'B':
                case 'C':
                    Pour_StartRecipe((uint8_t)(c - 'A'));
                    break;
                case 'a':
                case 'b':
                case 'c':
                    Pour_StartRecipe((uint8_t)(c - 'a'));
                    break;
                case '0':
                case 's':
                case 'S':
                    Pour_Stop();
                    break;
                default:
                    break;
            }
        }

        HAL_UART_Receive_IT(&huart6, &ble_rx_data, 1);
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART6)
    {
        ble_prefix_seen = 0;
        ble_line_active = 0;
        HAL_UART_Receive_IT(&huart6, &ble_rx_data, 1);
    }
}

const char *GetBottleName(uint8_t bottle_id)
{
    if (bottle_id < 1 || bottle_id > BOTTLE_COUNT)
    {
        return "";
    }
    return bottleName[bottle_id - 1];
}

uint16_t GetBottleVolume(uint8_t bottle_id)
{
    if (bottle_id < 1 || bottle_id > BOTTLE_COUNT)
    {
        return 0;
    }
    return bottleVolume[bottle_id - 1];
}

uint8_t GetBottleNamesVersion(void)
{
    return bottleNamesVersion;
}

static const BottleNamesRecord *NamesSlot(uint32_t slot)
{
    return (const BottleNamesRecord *)(NAMES_FLASH_ADDR + slot * sizeof(BottleNamesRecord));
}

static uint8_t IsNamesSlotErased(uint32_t slot)
{
    const uint32_t *word = (const uint32_t *)NamesSlot(slot);
    for (uint32_t i = 0; i < sizeof(BottleNamesRecord) / 4; i++)
    {
        if (word[i] != 0xFFFFFFFFu)
        {
            return 0;
        }
    }
    return 1;
}

static void BottleNames_Load(void)
{
    const BottleNamesRecord *last = NULL;
    uint32_t slot = 0;

    for (; slot < NAMES_SLOT_COUNT; slot++)
    {
        const BottleNamesRecord *rec = NamesSlot(slot);
        if (rec->magic == NAMES_MAGIC)
        {
            last = rec;
        }
        else if (IsNamesSlotErased(slot))
        {
            break;
        }
    }
    namesNextSlot = slot;

    if (last != NULL)
    {
        for (uint8_t i = 0; i < BOTTLE_COUNT; i++)
        {
            memcpy(bottleName[i], last->names[i], BOTTLE_NAME_MAX);
            bottleName[i][BOTTLE_NAME_MAX] = '\0';
            bottleVolume[i] = (last->volume[i] <= BOTTLE_VOLUME_MAX) ? last->volume[i] : 0;
        }
        bottleNamesVersion++;
    }
}

static HAL_StatusTypeDef BottleNames_EraseSector(void)
{
    FLASH_EraseInitTypeDef erase = {0};
    uint32_t sectorError = 0;

    erase.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase.Sector = NAMES_FLASH_SECTOR;
    erase.NbSectors = 1;
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    HAL_StatusTypeDef status = HAL_FLASHEx_Erase(&erase, &sectorError);

    SCB_InvalidateDCache_by_Addr((uint32_t *)NAMES_FLASH_ADDR, NAMES_FLASH_SIZE);
    namesNextSlot = 0;
    return status;
}

static void BottleNames_Save(void)
{
    BottleNamesRecord rec;
    memset(&rec, 0, sizeof(rec));

    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    memcpy(rec.names, bottleName, sizeof(rec.names));
    memcpy(rec.volume, bottleVolume, sizeof(rec.volume));
    bottleNamesDirty = 0;
    __set_PRIMASK(primask);
    rec.magic = NAMES_MAGIC;

    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_ALL_ERRORS);

    if (namesNextSlot >= NAMES_SLOT_COUNT || !IsNamesSlotErased(namesNextSlot))
    {
        if (BottleNames_EraseSector() != HAL_OK)
        {
            HAL_FLASH_Lock();
            return;
        }
    }

    uint32_t addr = (uint32_t)NamesSlot(namesNextSlot);
    const uint32_t *word = (const uint32_t *)&rec;
    for (uint32_t i = 0; i < sizeof(rec) / 4; i++)
    {
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + i * 4, word[i]) != HAL_OK)
        {
            break;
        }
    }
    SCB_InvalidateDCache_by_Addr((uint32_t *)(addr & ~31u), sizeof(rec) + 32);
    HAL_FLASH_Lock();

    namesNextSlot++;
}

/* USER CODE END 4 */

/* USER CODE BEGIN Header_StartDefaultTask */

/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN 5 */

  osDelay(500);

  hx711_offset = HX711_ReadAverage(20);

  for(;;)
  {
    waga_surowa = HX711_ReadAverage(10);

    waga_gramy = (int32_t)((waga_surowa - hx711_offset) / HX711_SCALE);

    if (bottleNamesDirty && !Pour_IsBusy() &&
        (HAL_GetTick() - bottleNamesChangedTick) >= NAMES_SAVE_DELAY_MS)
    {
        BottleNames_Save();
    }
    osDelay(100);
  }
  /* USER CODE END 5 */
}

void MPU_Config(void)
{
  MPU_Region_InitTypeDef MPU_InitStruct = {0};

  HAL_MPU_Disable();

  MPU_InitStruct.Enable = MPU_REGION_ENABLE;
  MPU_InitStruct.Number = MPU_REGION_NUMBER0;
  MPU_InitStruct.BaseAddress = 0x90000000;
  MPU_InitStruct.Size = MPU_REGION_SIZE_256MB;
  MPU_InitStruct.SubRegionDisable = 0x0;
  MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL0;
  MPU_InitStruct.AccessPermission = MPU_REGION_FULL_ACCESS;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_ENABLE;
  MPU_InitStruct.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);

  MPU_InitStruct.Number = MPU_REGION_NUMBER1;
  MPU_InitStruct.Size = MPU_REGION_SIZE_16MB;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_CACHEABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);

  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  /* USER CODE BEGIN Callback 0 */

  /* USER CODE END Callback 0 */
  if (htim->Instance == TIM6)
  {
    HAL_IncTick();
  }
  /* USER CODE BEGIN Callback 1 */

  /* USER CODE END Callback 1 */
}

void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */

  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT

void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */

  /* USER CODE END 6 */
}
#endif
