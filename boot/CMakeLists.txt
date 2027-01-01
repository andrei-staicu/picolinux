cmake_minimum_required(VERSION 3.13)
set(PICO_BOARD pico2_w)
set(PICO_PLATFORM rp2350-arm-s)
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(picoboot C CXX ASM)
pico_sdk_init()
# bt.c is used in place of the SDK's part for Bluetooth, which wants a heap
get_target_property(L cyw43_driver_picow INTERFACE_LINK_LIBRARIES)
list(REMOVE_ITEM L cybt_shared_bus)
set_target_properties(cyw43_driver_picow PROPERTIES INTERFACE_LINK_LIBRARIES "${L}")
add_executable(picoboot main.c update.c ap.c mdns.c net.c bt.c ssh.c crypto/monocypher.c crypto/monocypher-ed25519.c)
if(NETSIM)
	target_compile_definitions(picoboot PRIVATE NETSIM=1)
endif()
target_compile_options(picoboot PRIVATE $<$<COMPILE_LANGUAGE:C>:-Wno-unused-parameter>)
target_include_directories(picoboot PRIVATE ${CMAKE_CURRENT_LIST_DIR} ${CMAKE_CURRENT_LIST_DIR}/bt ../kernel)
target_link_libraries(picoboot pico_stdlib pico_multicore pico_stdio_usb pico_rand hardware_flash hardware_adc hardware_dma
	pico_cyw43_arch_lwip_poll pico_lwip_sntp)
pico_enable_stdio_usb(picoboot 0)
pico_enable_stdio_uart(picoboot 0)
# The start-up ROM leaves the flash at 50 MHz with a command before every read; PICO_EMBED_XIP_SETUP gives 75 MHz without one.
target_compile_definitions(picoboot PRIVATE CYW43_ENABLE_BLUETOOTH=1 CORE1_RAM=${CORE1_RAM} PICO_RUNTIME_SKIP_INIT_DEFAULT_ALARM_POOL=1 PICO_HEAP_SIZE=0 PICO_STACK_SIZE=0x800
	PICO_CORE1_STACK_SIZE=0 PICO_EMBED_XIP_SETUP=1 LIB_PICO_STDIO_USB=1 PICO_TIME_DEFAULT_ALARM_POOL_MAX_TIMERS=8
	USBD_MANUFACTURER="PicoLinux" USBD_PRODUCT="PicoLinux console")
# Core 1 owns only the RAM Linux is not given.
target_link_options(picoboot PRIVATE LINKER:--defsym=RAM_ORIGIN=${CORE1_RAM} LINKER:--defsym=RAM_LENGTH=${CORE1_LEN}
	LINKER:--print-memory-usage)
