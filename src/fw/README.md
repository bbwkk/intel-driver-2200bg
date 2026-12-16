# Firmware loader (Stage 2)

The Intel PRO/Wireless 2200BG is a FullMAC device: after every cold boot and
every resume from sleep it needs `ipw2200-bss.fw` (version 3.1) pushed into
the chip as three pieces — bootcode, ucode and main — before it will answer
any command.

This directory is a placeholder for that loader. Stage 1 deliberately ships
no firmware code; the plan agreed with AGENTS.md is:

1. load the image on `PASSIVE_LEVEL` (`ZwCreateFile` on
   `\SystemRoot\System32\drivers\ipw2200-bss.fw` or an embedded
   `const unsigned char[]` for the first bring-up);
2. split it with the documented offsets (bootcode / ucode / main);
3. download each section through `IWI_CSR_FW_*` registers, wait for
   `IWI_INTR_FW_INITED`, and log every transition through `[IWI2200]`.

Firmware files are Intel property; they are not vendored here. The operator
copies `ipw2200-bss.fw` into `dist/` (and to the target machine's
`System32\drivers`) as part of the Stage 2 test.
