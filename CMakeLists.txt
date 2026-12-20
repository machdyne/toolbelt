# Toolbelt: a boot manager for RP2040 and RP2350 boards (README.md, docs/).
#
#   cmake -B build -DTB_BOARD=werkzeug && make -C build      (or pico, ...)
#
# builds, for the board in boards/TB_BOARD.cmake:
#   toolbelt-BOARD.uf2         the installer: drop it on the RP2040's own drive
#                              (BOOTSEL held while plugging in or pressing RESET:
#                              the RPI-RP2 drive, or RP2350);
#                              it installs the Toolbelt that fits the board's
#                              flash and restarts into it
#   toolbelt-BOARD-NM.uf2      Toolbelt alone for an N MB flash, linked at its
#                              top (updates a board that has Toolbelt already)
# One build directory per board. The host tests are in test/ (make -C test).

cmake_minimum_required(VERSION 3.13)

set(TB_BOARD "" CACHE STRING "the board: a file in boards/ (werkzeug, pico, ...)")
if (NOT TB_BOARD)
	file(GLOB _b RELATIVE ${CMAKE_CURRENT_LIST_DIR}/boards ${CMAKE_CURRENT_LIST_DIR}/boards/*.cmake)
	string(REPLACE ".cmake" "" _b "${_b}")
	message(FATAL_ERROR "choose a board: -DTB_BOARD=NAME, one of: ${_b}")
endif()
set(TB_BOARD_FILE ${CMAKE_CURRENT_LIST_DIR}/boards/${TB_BOARD}.cmake)
if (NOT EXISTS ${TB_BOARD_FILE})
	message(FATAL_ERROR "no board ${TB_BOARD}: no boards/${TB_BOARD}.cmake (docs/boards.md)")
endif()

# the defaults of src/tb_board.h, then the board's own
set(TB_DRIVE_LABEL "TOOLBELT")
set(TB_LED_MENU -1)
set(TB_LED_MENU_ACTIVE_LOW 0)
set(TB_LED_BUSY -1)
set(TB_LED_BUSY_ACTIVE_LOW 0)
set(TB_BUTTON 1)
set(TB_PICO_PLATFORM rp2040)
include(${TB_BOARD_FILE})
# the chip: rp2040 (with the board's flash set-up code, TB_BOOT2), or
# rp2350-arm-s (the RP2350's Arm cores; no boot2: src/tb_rp2350.h)
set(_req TB_BOARD_NAME TB_PICO_BOARD TB_FLASH_SIZES)
if (TB_PICO_PLATFORM STREQUAL "rp2040")
	list(APPEND _req TB_BOOT2)
elseif (NOT TB_PICO_PLATFORM STREQUAL "rp2350-arm-s")
	message(FATAL_ERROR "boards/${TB_BOARD}.cmake: TB_PICO_PLATFORM ${TB_PICO_PLATFORM}: rp2040 or rp2350-arm-s")
endif()
foreach(v ${_req})
	if (NOT DEFINED ${v})
		message(FATAL_ERROR "boards/${TB_BOARD}.cmake does not set ${v}")
	endif()
endforeach()
string(LENGTH "${TB_DRIVE_LABEL}" _l)
if (_l GREATER 11)
	message(FATAL_ERROR "TB_DRIVE_LABEL: at most 11 characters")
endif()

# the version: here only (the release workflow checks a tag v1.2 against it)
set(TB_VERSION 1.5)
# USB bcdDevice 0x1Mmm for Toolbelt M.mm: Toolbelt shares Machdyne's USB ID
# with Müsli (2E8A:1025, bcdDevice below 0x1000); this tells them apart
string(REGEX MATCH "^([0-9]+)\\.([0-9]+)" _v "${TB_VERSION}")
math(EXPR TB_USB_BCD "0x1000 + ${CMAKE_MATCH_1} * 256 + (${CMAKE_MATCH_2} / 10) * 16 + ${CMAKE_MATCH_2} % 10" OUTPUT_FORMAT HEXADECIMAL)
set(TB_URL "https://github.com/machdyne/toolbelt")

# The SDK's board file (boards/sdk/ first: boards Toolbelt adds itself)
list(APPEND PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards/sdk)
set(PICO_BOARD ${TB_PICO_BOARD} CACHE STRING "Board type" FORCE)
set(PICO_PLATFORM ${TB_PICO_PLATFORM} CACHE STRING "the chip" FORCE)
# The SDK's flash routines refuse (hard_assert) any write beyond
# PICO_FLASH_SIZE_BYTES, and board files say the smallest size (Werkzeug: 1
# MB). Toolbelt and its installer write up to the top of the largest flash
# the board comes with; tb_layout.h keeps each build inside its own.
set(_max 0)
foreach(mb ${TB_FLASH_SIZES})
	if (NOT mb MATCHES "^(1|2|4|8|16)$")
		message(FATAL_ERROR "TB_FLASH_SIZES: ${mb}: one of 1 2 4 8 16 (MB)")
	endif()
	if (mb GREATER _max)
		set(_max ${mb})
	endif()
endforeach()
math(EXPR TB_FLASH_MAX_BYTES "${_max} * 1048576")
set(PICO_FLASH_SIZE_BYTES ${TB_FLASH_MAX_BYTES})
add_compile_definitions(PICO_FLASH_SIZE_BYTES=${TB_FLASH_MAX_BYTES})

include(pico_sdk_import.cmake)
project(toolbelt C CXX ASM)
pico_sdk_init()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(TB ${CMAKE_CURRENT_LIST_DIR})
set(TB_BIN2C ${Python3_EXECUTABLE} ${TB}/tools/bin2c.py)

# the board, for src/tb_board.h
set(TB_BOARD_DEFS
	TB_BOARD_ID="${TB_BOARD}" TB_BOARD_NAME="${TB_BOARD_NAME}" TB_DRIVE_LABEL="${TB_DRIVE_LABEL}"
	TB_LED_MENU=${TB_LED_MENU} TB_LED_MENU_ACTIVE_LOW=${TB_LED_MENU_ACTIVE_LOW}
	TB_LED_BUSY=${TB_LED_BUSY} TB_LED_BUSY_ACTIVE_LOW=${TB_LED_BUSY_ACTIVE_LOW}
	TB_BUTTON=${TB_BUTTON} TB_VERSION="${TB_VERSION}" TB_USB_BCD=${TB_USB_BCD})

if (PICO_RP2040)
	set(TB_BOOT2_SRC ${PICO_SDK_PATH}/src/rp2040/boot_stage2/${TB_BOOT2}.S)
	if (NOT EXISTS ${TB_BOOT2_SRC})
		message(FATAL_ERROR "TB_BOOT2: no ${TB_BOOT2}.S in the SDK's src/rp2040/boot_stage2/")
	endif()
endif()

set(TB_CORE
	${TB}/src/tb_crc.c ${TB}/src/tb_image.c ${TB}/src/tb_rp2350.c ${TB}/src/tb_copy.c ${TB}/src/tb_disk.c
	${TB}/src/tb_state.c ${TB}/src/tb_config.c ${TB}/src/tb_menu.c ${TB}/src/tb_menu_vt.c ${TB}/lib/tbui/tbui.c ${TB}/src/tb_boot.c
	${TB}/src/tb_sys.c ${TB}/src/diskio.c)

add_library(tb_fatfs STATIC ${TB}/fatfs/ff.c ${TB}/fatfs/ffunicode.c)
target_include_directories(tb_fatfs PUBLIC ${TB}/fatfs ${TB}/src ${TB}/lib/tbui)
target_compile_options(tb_fatfs PRIVATE -w)

# Toolbelt for one flash size, linked at the top of the flash; on the
# RP2040 with its flash set-up code (the board's boot2 with the exit of
# boot2/), on the RP2350 with its entry table there (src/tb_rp2350.h).
function(toolbelt_variant MB)
	set(NAME toolbelt-${TB_BOARD}-${MB}m)
	math(EXPR FLASH "${MB} * 1048576")
	math(EXPR ORIGIN "0x10000000 + ${FLASH} - 0x20000" OUTPUT_FORMAT HEXADECIMAL)
	set(B2H "")
	if (PICO_RP2040)
		set(B2 ${NAME}_boot2)
		pico_define_boot_stage2(${B2} ${TB_BOOT2_SRC})
		target_include_directories(${B2} BEFORE PRIVATE ${TB}/boot2)
		target_compile_definitions(${B2} PRIVATE TB_ENTRY=${ORIGIN})
		set(B2H ${CMAKE_CURRENT_BINARY_DIR}/${NAME}/tb_boot2.h)
		add_custom_command(OUTPUT ${B2H}
			DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/${B2}.bin ${TB}/tools/bin2c.py
			COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/${NAME}
			COMMAND ${TB_BIN2C} --boot2 ${CMAKE_CURRENT_BINARY_DIR}/${B2}.bin ${B2H} tb_boot2
			VERBATIM)
		set(LD_IN ${TB}/src/toolbelt.ld.in)
	else()
		set(LD_IN ${TB}/src/toolbelt_rp2350.ld.in)
	endif()

	set(TB_ORIGIN ${ORIGIN})
	set(TB_LENGTH 0x1F000)
	configure_file(${LD_IN} ${CMAKE_CURRENT_BINARY_DIR}/${NAME}.ld @ONLY)

	add_executable(${NAME}
		${TB}/src/main.c ${TB}/src/usb.c ${TB}/src/tb_early.c ${TB}/src/tb_flash_rp2040.c
		${TB_CORE} ${B2H})
	target_compile_definitions(${NAME} PRIVATE TB_FLASH=${FLASH} ${TB_BOARD_DEFS}
		PICO_STACK_SIZE=0x1000)
	# the early entry runs before the C runtime: no calls the compiler might
	# add for loops (memset, memcpy go through ROM tables set up later)
	set_source_files_properties(${TB}/src/tb_early.c ${TB}/src/tb_crc.c ${TB}/src/tb_boot.c
		${TB}/src/tb_state.c PROPERTIES COMPILE_OPTIONS "-fno-tree-loop-distribute-patterns")
	# the menu: small rather than fast
	set_source_files_properties(${TB}/src/tb_menu.c ${TB}/src/tb_menu_vt.c ${TB}/lib/tbui/tbui.c PROPERTIES COMPILE_OPTIONS "-Os")
	target_include_directories(${NAME} PRIVATE ${TB}/src ${TB}/lib/tbui ${CMAKE_CURRENT_BINARY_DIR}/${NAME})
	target_compile_options(${NAME} PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation)
	pico_set_linker_script(${NAME} ${CMAKE_CURRENT_BINARY_DIR}/${NAME}.ld)
	pico_set_program_name(${NAME} "Toolbelt")
	pico_set_program_description(${NAME} "Toolbelt for ${TB_BOARD_NAME}, ${MB} MB of flash")
	pico_set_program_version(${NAME} "${TB_VERSION}")
	pico_set_program_url(${NAME} "${TB_URL}")
	target_link_libraries(${NAME} pico_stdlib pico_unique_id pico_bootrom hardware_flash
		hardware_watchdog hardware_sync tinyusb_device tb_fatfs)
	pico_add_extra_outputs(${NAME})
endfunction()

# The installer: an ordinary app at the start of the flash, carrying one
# Toolbelt per flash size. payload.h (written now) lists them; the build
# makes the headers it includes from each Toolbelt build.
set(INST ${CMAKE_CURRENT_BINARY_DIR}/installer)
set(INST_H ${INST}/payload.h)
set(INST_GEN "")
set(INST_CMDS COMMAND ${CMAKE_COMMAND} -E make_directory ${INST})
set(INST_DEPS ${TB}/tools/bin2c.py)
set(_inc "")
set(_tab "")
foreach(mb ${TB_FLASH_SIZES})
	toolbelt_variant(${mb})
	set(V toolbelt-${TB_BOARD}-${mb}m)
	list(APPEND INST_DEPS ${V})
	list(APPEND INST_GEN ${INST}/tb${mb}m.h)
	list(APPEND INST_CMDS
		COMMAND ${TB_BIN2C} --pad 4096 ${CMAKE_CURRENT_BINARY_DIR}/${V}.bin ${INST}/tb${mb}m.h tb_image_${mb}m)
	string(APPEND _inc "#include \"tb${mb}m.h\"\n")
	if (PICO_RP2040)
		list(APPEND INST_DEPS ${CMAKE_CURRENT_BINARY_DIR}/${V}_boot2.bin)
		list(APPEND INST_GEN ${INST}/b${mb}m.h)
		list(APPEND INST_CMDS
			COMMAND ${TB_BIN2C} --boot2 ${CMAKE_CURRENT_BINARY_DIR}/${V}_boot2.bin ${INST}/b${mb}m.h tb_boot2_${mb}m)
		string(APPEND _inc "#include \"b${mb}m.h\"\n")
		string(APPEND _tab "\t{ ${mb}u << 20, tb_image_${mb}m, sizeof tb_image_${mb}m, tb_boot2_${mb}m },\n")
	else()
		string(APPEND _tab "\t{ ${mb}u << 20, tb_image_${mb}m, sizeof tb_image_${mb}m, 0 },\n")
	endif()
endforeach()
file(WRITE ${INST_H} "/* generated by CMakeLists.txt: the Toolbelt builds in the installer */\n${_inc}\nstatic const struct tb_payload tb_payload[] = {\n${_tab}};\n")
add_custom_command(OUTPUT ${INST_GEN} DEPENDS ${INST_DEPS} ${INST_CMDS} VERBATIM)

set(INSTALLER toolbelt-${TB_BOARD})
add_executable(${INSTALLER} ${TB}/installer/installer.c ${TB}/src/tb_crc.c ${TB}/src/tb_state.c ${INST_GEN})
target_include_directories(${INSTALLER} PRIVATE ${TB}/src ${TB}/lib/tbui ${INST})
target_compile_definitions(${INSTALLER} PRIVATE ${TB_BOARD_DEFS})
target_compile_options(${INSTALLER} PRIVATE -Wall -Wextra -Wno-unused-parameter)
pico_set_program_name(${INSTALLER} "Toolbelt installer")
pico_set_program_description(${INSTALLER} "installs Toolbelt ${TB_VERSION} on ${TB_BOARD_NAME}")
pico_set_program_version(${INSTALLER} "${TB_VERSION}")
pico_set_program_url(${INSTALLER} "${TB_URL}")
target_link_libraries(${INSTALLER} pico_stdlib hardware_flash hardware_watchdog hardware_sync)
pico_add_extra_outputs(${INSTALLER})
