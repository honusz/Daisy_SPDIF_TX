/**
 * SPDIF TX Test - Daisy Seed 
 *
 * Outputs a 16-bit 48Khz Stereo WAV file via S/PDIF on SAI2 Block A (PD11).
 * This is a standalone test - does NOT use libDaisy's audio path.
 * 
 * 	 Bare-bones Output Circuit: 
 * 
 *          100nF
 *   PD11 ---||-----330ohm--+--------- coax S/PDIF signal out
 *                          |
 *                        100ohm
 *                          |
 *  Ground -----------------+--------- coax signal ground
 * 
 * 
 */

#include "daisy_seed.h"
#include "sys/fatfs.h"

using namespace daisy;

// Test WAV file name. Should be in root dir of SD Card.
#define FILENAME         "track3.wav"

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------
#define SPDIF_SAMPLE_RATE       48000
#define SPDIF_SUBFRAMES_PER_BLOCK (192 * 2)  // One S/PDIF block = 192 frames x 2 ch
#define TRANSFER_UNIT           SPDIF_SUBFRAMES_PER_BLOCK

// ---------------------------------------------------------------------------
// Globals
// ---------------------------------------------------------------------------
static DaisySeed hw;

// SAI / SPDIF 
static SAI_HandleTypeDef hsai_spdif_tx;
static DMA_HandleTypeDef hdma_sai2_a;

// Double-buffered DMA TX buffer
// Must be in a DMA-accessible memory region (not DTCM)
static uint32_t spdif_tx_buf[2][TRANSFER_UNIT] __attribute__((section(".sram1_bss")));

static volatile uint32_t tx_half_count = 0;
static volatile uint32_t tx_full_count = 0;
static volatile uint32_t tx_err_count = 0;

// SDMMC / WAV
SdmmcHandler    sd;
FatFSInterface  fsi;
static constexpr const size_t kTransferSize = 16384;
static WavPlayer<kTransferSize> player;


// ---------------------------------------------------------------------------
// Fill a half-buffer with SPDIF-formatted sine wave samples
// ---------------------------------------------------------------------------
static void FillSpdifBuffer(uint32_t* buf, size_t num_subframes)
{
    for (size_t i = 0; i < num_subframes; i+=2)
    {
        // // Pack into SPDIF subframe format:
        // // Bits [31:8] = 24-bit audio sample
        // // Bits [7:0]  = 0 (validity, user, channel status, parity - SAI should handle these)
        float sample[2] = {0};
        player.Stream(sample, 2);
        buf[i] = f2s16(sample[0]) << 8;
        buf[i+1] = f2s16(sample[1]) << 8;
    }
}


// ---------------------------------------------------------------------------
// DMA Callbacks
// ---------------------------------------------------------------------------
extern "C" void HAL_SAI_TxHalfCpltCallback(SAI_HandleTypeDef* hsai)
{
    if (hsai->Instance == SAI2_Block_A)
    {
        FillSpdifBuffer(spdif_tx_buf[0], TRANSFER_UNIT);
        tx_half_count++;
    }
}

extern "C" void HAL_SAI_TxCpltCallback(SAI_HandleTypeDef* hsai)
{
    if (hsai->Instance == SAI2_Block_A)
    {
        FillSpdifBuffer(spdif_tx_buf[1], TRANSFER_UNIT);
        tx_full_count++;
    }
}

extern "C" void HAL_SAI_ErrorCallback(SAI_HandleTypeDef* hsai)
{
    if (hsai->Instance == SAI2_Block_A)
    {
        uint32_t err = HAL_SAI_GetError(hsai);
		tx_err_count++;
        (void)err;
    }
}

// ---------------------------------------------------------------------------
// IRQ Handlers
// ---------------------------------------------------------------------------
extern "C" void DMA2_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_sai2_a);
}

extern "C" void SAI2_IRQHandler(void)
{
    HAL_SAI_IRQHandler(&hsai_spdif_tx);
}

// ---------------------------------------------------------------------------
// Helper: print a register value
// ---------------------------------------------------------------------------
static void PrintReg(const char* name, uint32_t val)
{
    char buf[80];
    snprintf(buf, sizeof(buf), "  %s = 0x%08lX", name, val);
    hw.PrintLine(buf);
}

// ---------------------------------------------------------------------------
// Debug: print relevant register state for verification
// ---------------------------------------------------------------------------
static void PrintDebugInfo(void)
{
    hw.PrintLine("=== SPDIF TX Debug Info ===");
    PrintReg("RCC->CR       ", RCC->CR);
    PrintReg("RCC->PLLCKSELR", RCC->PLLCKSELR);
    PrintReg("RCC->PLL3DIVR ", RCC->PLL3DIVR);
    PrintReg("RCC->PLL3FRACR", RCC->PLL3FRACR);
    PrintReg("RCC->D2CCIP1R ", RCC->D2CCIP1R);
    PrintReg("RCC->PLLCFGR  ", RCC->PLLCFGR);
    PrintReg("SAI2A->CR1    ", SAI2_Block_A->CR1);
    PrintReg("SAI2A->CR2    ", SAI2_Block_A->CR2);
    PrintReg("SAI2A->FRCR   ", SAI2_Block_A->FRCR);
    PrintReg("SAI2A->SLOTR  ", SAI2_Block_A->SLOTR);
    PrintReg("SAI2A->SR     ", SAI2_Block_A->SR);
    PrintReg("DMA2_S5->CR   ", DMA2_Stream5->CR);
    PrintReg("DMA2_S5->NDTR ", (uint32_t)DMA2_Stream5->NDTR);
    hw.PrintLine("===========================");
}


// ---------------------------------------------------------------------------
// Initialize SAI2 Block A for SPDIF TX output on PD11
// ---------------------------------------------------------------------------
static bool InitSAI2_SPDIF_TX(void)
{
    // -- Enable clocks --
    __HAL_RCC_SAI2_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_DMA2_CLK_ENABLE();

    // -- Configure PD11 as SAI2_SD_A (AF10) --
    GPIO_InitTypeDef gpio = {};
    gpio.Pin       = GPIO_PIN_11;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF10_SAI2;
    HAL_GPIO_Init(GPIOD, &gpio);

    // -- Configure DMA2 Stream5 for SAI2_A TX --
    hdma_sai2_a.Instance                 = DMA2_Stream5;
    hdma_sai2_a.Init.Request             = DMA_REQUEST_SAI2_A;
    hdma_sai2_a.Init.Direction           = DMA_MEMORY_TO_PERIPH;
    hdma_sai2_a.Init.PeriphInc           = DMA_PINC_DISABLE;
    hdma_sai2_a.Init.MemInc              = DMA_MINC_ENABLE;
    hdma_sai2_a.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
    hdma_sai2_a.Init.MemDataAlignment    = DMA_MDATAALIGN_WORD;
    hdma_sai2_a.Init.Mode                = DMA_CIRCULAR;
    hdma_sai2_a.Init.Priority            = DMA_PRIORITY_HIGH;
    hdma_sai2_a.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
   
    if (HAL_DMA_Init(&hdma_sai2_a) != HAL_OK) return false;

    // Link DMA to SAI TX
    __HAL_LINKDMA(&hsai_spdif_tx, hdmatx, hdma_sai2_a);
    __HAL_LINKDMA(&hsai_spdif_tx, hdmarx, hdma_sai2_a);

    // Enable DMA interrupt
    HAL_NVIC_SetPriority(DMA2_Stream5_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(DMA2_Stream5_IRQn);

    // Enable SAI interrupt (needed by HAL internally)
    HAL_NVIC_SetPriority(SAI2_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(SAI2_IRQn);

    // -- Configure SAI2 Block A for SPDIF TX --
    hsai_spdif_tx.Instance               = SAI2_Block_A;
    hsai_spdif_tx.Init.Protocol          = SAI_SPDIF_PROTOCOL;
    hsai_spdif_tx.Init.AudioMode         = SAI_MODEMASTER_TX;
    hsai_spdif_tx.Init.Synchro           = SAI_ASYNCHRONOUS;
    hsai_spdif_tx.Init.OutputDrive       = SAI_OUTPUTDRIVE_DISABLE;
    hsai_spdif_tx.Init.FIFOThreshold     = SAI_FIFOTHRESHOLD_EMPTY;
    hsai_spdif_tx.Init.SynchroExt        = SAI_SYNCEXT_DISABLE;
    hsai_spdif_tx.Init.MonoStereoMode    = SAI_STEREOMODE;
    hsai_spdif_tx.Init.CompandingMode    = SAI_NOCOMPANDING;
    hsai_spdif_tx.Init.TriState          = SAI_OUTPUT_NOTRELEASED;

    hsai_spdif_tx.Init.DataSize          = SAI_DATASIZE_32;
    hsai_spdif_tx.Init.NoDivider         = SAI_MASTERDIVIDER_ENABLE;
    hsai_spdif_tx.Init.AudioFrequency    = SAI_AUDIO_FREQUENCY_48K;

    if (HAL_SAI_Init(&hsai_spdif_tx) != HAL_OK) return false;

    return true;
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------
int main(void)
{
    // Initialize Daisy hardware (clocks, UART, etc.)
    hw.Init();
    hw.StartLog();

    HAL_Delay(500);
    hw.PrintLine("");
    hw.PrintLine("SPDIF TX Test Starting...");

    // Step 1: Initialize SAI2 for SPDIF TX
    hw.PrintLine("Initializing SAI2 SPDIF TX...");
    if (!InitSAI2_SPDIF_TX())
    {
        hw.PrintLine("ERROR: SAI2 init failed!");
        while(1) { HAL_Delay(100); }
    }
    hw.PrintLine("SAI2 SPDIF TX initialized on PD11");
	char buf[80];
	uint32_t mckdiv = (SAI2_Block_A->CR1 >> 20) & 0xF;
    snprintf(buf, sizeof(buf), "  MCKDIV = %lu", mckdiv);
    hw.PrintLine(buf);

	// Step 2: Initialize SDMMC
	// Speed & BusWidth may need to be backed off as hardware dictates
    SdmmcHandler::Config sdcfg;
    sdcfg.Defaults();
    sdcfg.speed = SdmmcHandler::Speed::FAST;
    sdcfg.width = SdmmcHandler::BusWidth::BITS_4;
    sd.Init(sdcfg);
    fsi.Init(FatFSInterface::Config::Media::MEDIA_SD);
    f_mount(&fsi.GetSDFileSystem(), "/", 1);

    // Step 3: Initialize WavPlayer
    if (player.Init(FILENAME) != WavPlayer<kTransferSize>::Result::Ok) {
	  	hw.PrintLine("WavPlayer Init Failed");
		while(true) {
			// Blink really fast if there was a problem
			hw.SetLed((System::GetNow() & 127) < 63);
		}
    }

    // Step 4: Start Player
    player.SetLooping(true);
    player.SetPlaying(true);
    player.Restart();

    // Step 5: Pre-fill both buffer halves with wav data
    FillSpdifBuffer(spdif_tx_buf[0], TRANSFER_UNIT);
    FillSpdifBuffer(spdif_tx_buf[1], TRANSFER_UNIT);

    // Step 6: Start DMA transmission
    hw.PrintLine("Starting DMA...");
    HAL_StatusTypeDef status = HAL_SAI_Transmit_DMA(
        &hsai_spdif_tx,
        (uint8_t*)spdif_tx_buf,
        2 * TRANSFER_UNIT
    );

    if (status != HAL_OK)
    {
        char buf[80];
        snprintf(buf, sizeof(buf), "ERROR: HAL_SAI_Transmit_DMA returned %d", (int)status);
        hw.PrintLine(buf);
        snprintf(buf, sizeof(buf), "SAI Error code: 0x%08lX", HAL_SAI_GetError(&hsai_spdif_tx));
        hw.PrintLine(buf);
        while(1) { HAL_Delay(100); }
    }

    hw.PrintLine("DMA started! Outputting wav file on PD11.");
    PrintDebugInfo();

    // Step 7: Main loop
    uint32_t last_print = HAL_GetTick();
    bool led_state = false;

    while (1)
    {
        player.Prepare();
        uint32_t now = HAL_GetTick();
        if (now - last_print >= 2000)
        {
            char buf[128];
            snprintf(buf, sizeof(buf),
                "TX callbacks: half=%lu full=%lu err=%lu  SAI2A_SR=0x%08lX  DMA_NDTR=%lu",
                tx_half_count, tx_full_count, tx_err_count,
                SAI2_Block_A->SR,
                (uint32_t)DMA2_Stream5->NDTR);
            hw.PrintLine(buf);

            led_state = !led_state;
            hw.SetLed(led_state);
            last_print = now;
        }
    }
}