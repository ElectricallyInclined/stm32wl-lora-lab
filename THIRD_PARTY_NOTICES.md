# LoRaLab licensing and third-party notices

## What the MIT license covers

Mark Parrish (ElectricallyInclined) licenses the following original LoRaLab material under the [MIT License](LICENSE). Keep the copyright and permission notice when redistributing copies or substantial portions.

- The Windows monitor and launcher in [monitor](monitor/)
- The pairing tool, monitor tests and [storage tests](tests/settings.c)
- The independently written radio application in [subghz_phy_app.c](firmware/LoRaButton/SubGHz_Phy/App/subghz_phy_app.c), its matching header and [settings_store.h](firmware/LoRaButton/SubGHz_Phy/App/settings_store.h)
- Original LoRaLab documentation and the range monitor screenshot, excluding third-party material

The MIT grant covers only rights in those original contributions. Existing vendor terms continue to govern third-party material, including modified vendor files. A combined firmware image contains components under multiple licenses.

## STM32CubeWL

The firmware uses STM32CubeWL 1.3.1. Keep the [package terms and component table](firmware/LoRaButton/Package_license.md), [project license](firmware/LoRaButton/LICENSE.txt), individual copyright headers and component license files with the applicable source. The package terms identify exceptions and take precedence where the component notice refers to them.

| Material under firmware/LoRaButton | Applicable notices |
| --- | --- |
| ST project scaffolding, startup, linker script, generated code and ST-derived application files | See the ST package and project terms above, including the SLA0044 fallback where applicable. The ST software license restricts covered code and derivatives to use with ST microcontrollers or microprocessors and limits relicensing. |
| CMSIS and STM32WL device support | [Apache 2.0](firmware/LoRaButton/Drivers/CMSIS/LICENSE.txt) and [device notice](firmware/LoRaButton/Drivers/CMSIS/Device/ST/STM32WLxx/LICENSE.txt) |
| STM32WL HAL and Nucleo board support | BSD-3-Clause under the package table. See [HAL](firmware/LoRaButton/Drivers/STM32WLxx_HAL_Driver/LICENSE.txt) and [BSP](firmware/LoRaButton/Drivers/BSP/STM32WLxx_Nucleo/LICENSE.txt). |
| ST utilities | BSD-3-Clause under the package table. See [low power](firmware/LoRaButton/Utilities/lpm/tiny_lpm/LICENSE.txt), [trace](firmware/LoRaButton/Utilities/trace/adv_trace/LICENSE.txt), [miscellaneous](firmware/LoRaButton/Utilities/misc/LICENSE.txt), [sequencer](firmware/LoRaButton/Utilities/sequencer/LICENSE.txt) and [timer](firmware/LoRaButton/Utilities/timer/LICENSE.txt). |
| SubGHz PHY and radio driver | Preserve the [ST component notice](firmware/LoRaButton/Middlewares/Third_Party/SubGHz_Phy/LICENSE.txt), [Semtech Clear BSD license](firmware/LoRaButton/Middlewares/Third_Party/SubGHz_Phy/LICENSE) and file-specific notices. LoRaLab modifies radio.c to override low data rate optimization. |

When distributing firmware or porting the application, check the terms for each included component. Preserve required attribution, conditions and disclaimers in source and accompanying binary distribution materials as applicable. The [BSD-3-Clause text](https://opensource.org/license/bsd-3-clause) is referenced by several ST notices.

## Board photograph

The README embeds the [NUCLEO-WL55JC photograph from Zephyr's board documentation](https://github.com/zephyrproject-rtos/zephyr/blob/8dc3f856229ce083c956aa301c31a23e65bd8cd8/boards/st/nucleo_wl55jc/doc/img/nucleo_wl55jc.jpg). The photograph remains subject to its own rights and is excluded from LoRaLab's MIT grant.
