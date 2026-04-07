# Daisy_SPDIF_TX
Proof of concept for SPDIF TX via SAI2 on Electrosmith Daisy Seed.    
Author: [Honusz](https://github.com/honusz)    
Date:   April 2026    


## Description
This demonstration uses libDaisy's WavWriter (ver>=8.0.1) to output SPDIF at 48khz through SAI2.
Currently using HAL, but this could likely be made to work with Audio/SAIHandle, though that will require some changes to allow for non-standard I2S protocols.

## Software Setup
### Clocks
No PLL clock adjustments should be required. Using `SAI_MASTERDIVIDER_ENABLE` allows SAI to set the appropriate MCK divider.

### WAV File
Tested with Stereo 48khz 16-bit WAV. 

## Hardware Setup
### Daisy Seed Rev 7
### [Digilent Pmod MicroSD Card Reader](https://digilent.com/shop/pmod-microsd-microsd-card-slot/)
I have this connected via a custom proto breakout board which allows higher speed & bus width, which may need to be throttled down on if used with jumpers.
### SPDIF to Coax Breakout
One of these should be sufficient for outputting at SPDIF voltage levels, but it's just a simple resistor divider and DC blocker.   
https://www.amazon.com/Akozon-Electrical-Components-Motherboard-Appliance/dp/B0BZ8NNLFT/   
https://www.amazon.ca/dp/B0C3Y7ZCG5   
I haven't tried with TOSLink optical, but it should work as well. 
### Denon X1800 Mixer
Any SPDIF Receiver should do.

## Hardware Debugging
I used an Saleae Logic 8 analyzer with the [saleae_spdif LLA](https://github.com/pfrench42/saleae_spdif). This did require a few fixes to get it to work on MacOS, specifically [this switch-case](https://github.com/pfrench42/saleae_spdif/blob/master/source/spdifAnalyzerResults.cpp#L155) was returning prematurely. I'll have a PR for that, but may also work on porting to LogicV2 when I have a chance.

## TO-DO / Burning Questions
* Need to verify whether Channel Status is being generated correctly by HAL_SAI, I'm not sure the Saleae LLA above is parsing this correctly.
* Some SAI_Config settings may be redundant when `SAI_PROTOCOL_SPDIF` is selected.
* Signed 24-bit wav should work, think we just need to bitshift << 4