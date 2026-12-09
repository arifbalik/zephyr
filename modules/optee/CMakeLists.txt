# SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
# SPDX-License-Identifier: Apache-2.0

zephyr_get(OPTEE_BIN_DIR)

if(CONFIG_BUILD_WITH_OPTEE AND NOT OPTEE_BIN_DIR)
  set(OPTEE_BINARY_DIR ${CMAKE_BINARY_DIR}/optee)

  include(ExternalProject)

  set(optee_image_info MAP "name: optee, source-dir: ${ZEPHYR_OPTEE_MODULE_DIR}")
  build_info(images VALUE ${optee_image_info})

  if(NOT DEFINED OPTEE_PLATFORM)
    set(OPTEE_PLATFORM "${CONFIG_OPTEE_PLATFORM}")
  endif()
  if(OPTEE_PLATFORM STREQUAL "")
    message(FATAL_ERROR "CONFIG_BUILD_WITH_OPTEE needs an OP-TEE platform name: "
                        "set CONFIG_OPTEE_PLATFORM or OPTEE_PLATFORM")
  endif()

  find_program(MAKE_EXECUTABLE NAMES make REQUIRED)

  if(CMAKE_GENERATOR STREQUAL "Unix Makefiles")
    set(MAKE_COMMAND "$(MAKE)")
  else()
    set(MAKE_COMMAND ${MAKE_EXECUTABLE})
  endif()

  ExternalProject_Add(
    optee
    SOURCE_DIR ${ZEPHYR_OPTEE_MODULE_DIR}
    BINARY_DIR ${OPTEE_BINARY_DIR}
    CONFIGURE_COMMAND ""
    BUILD_COMMAND
      ${MAKE_COMMAND} -C ${ZEPHYR_OPTEE_MODULE_DIR}
        O=${OPTEE_BINARY_DIR}
        PLATFORM=${OPTEE_PLATFORM}
        CROSS_COMPILE=${CROSS_COMPILE}
        PYTHON3=${PYTHON_EXECUTABLE}
        ${OPTEE_EXTRA_ARGS}
    INSTALL_COMMAND ""
    BUILD_ALWAYS True
    USES_TERMINAL_BUILD True
    BUILD_BYPRODUCTS
      ${OPTEE_BINARY_DIR}/core/tee-header_v2.bin
      ${OPTEE_BINARY_DIR}/core/tee-pager_v2.bin
      ${OPTEE_BINARY_DIR}/core/tee-pageable_v2.bin
  )
endif()
