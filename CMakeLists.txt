cmake_minimum_required(VERSION 3.20)

project(MY-RP6502-PROJECT C ASM)

add_subdirectory(tools)

add_executable(picomatrix)
# ROM: commands
rp6502_asset(picomatrix help src/picomatrix.hlp)
rp6502_asset(picomatrix [font8x8]matrix.bmp assets/fonts/[font8x8]experiment2.bmp)
rp6502_asset(picomatrix [font8x8]rabbitatascii.bmp assets/fonts/[font8x8]rabbitatascii.bmp)
rp6502_asset(picomatrix qrcode_for.bmp assets/qrcode_for.bmp)
rp6502_asset(picomatrix qrcode_for_rabbit.bmp assets/qrcode_for_rabbit.bmp)
rp6502_asset(picomatrix qrcode_for_lir.bmp assets/qrcode_for_lir.bmp)
rp6502_asset(picomatrix qrcode_for_ag.bmp assets/qrcode_for_ag.bmp)
rp6502_asset(picomatrix qrcode_for_lirag.bmp assets/qrcode_for_lirag.bmp)
rp6502_executable(picomatrix DATA 0x0200 RESET 0x0200)
target_sources(picomatrix PRIVATE src/picomatrix.c)
target_link_libraries(picomatrix PRIVATE rp6502)
