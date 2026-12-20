cmake_minimum_required(VERSION 3.22.1)
project("groundpay_core" LANGUAGES C)

set(PKGS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../../packages")

add_library(groundpay_core SHARED
    ${PKGS_DIR}/src_nfc_tap/capture_nfc_tap.c
    ${PKGS_DIR}/pkg_hw_distance_bound/gs_distance_bound.c
    ${PKGS_DIR}/pkg_flowstate_coin/gs_flowstate_core.c
    ${PKGS_DIR}/pkg_crypto_ledger/gs_flowstate_ledger.c
    groundpay_jni.c
)

target_include_directories(groundpay_core PRIVATE
    ${PKGS_DIR}/src_nfc_tap
    ${PKGS_DIR}/pkg_hw_distance_bound
    ${PKGS_DIR}/pkg_flowstate_coin
    ${PKGS_DIR}/pkg_crypto_ledger
)

target_compile_options(groundpay_core PRIVATE
    -O3 -std=c11 -ffp-contract=off -Wall -Wextra -Werror -Wshadow
)

target_link_options(groundpay_core PRIVATE
    -Wl,-z,max-page-size=16384
)

target_link_libraries(groundpay_core m log)
