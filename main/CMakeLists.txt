# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
idf_component_register(
	SRCS
		"main.c"
		"entry.c"
	PRIV_REQUIRES
		esp_app_format
		fatfs
		nvs_flash
		badge-bsp
		outlaws
		tpk_sdlog
		tpk_crashlog
	INCLUDE_DIRS
		"."
)
if(OL_TEST)
	target_compile_definitions(${COMPONENT_LIB} PRIVATE OL_TEST=1 LOG_LOCAL_LEVEL=ESP_LOG_INFO)
endif()
if(OL_RELEASE)
	target_compile_definitions(${COMPONENT_LIB} PRIVATE OL_RELEASE=1)
endif()

# entry.c runs before ESP-IDF's own start-up code.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,-e,ol_call_start_cpu0" "-Wl,-u,ol_call_start_cpu0")
