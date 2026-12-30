cmake_minimum_required(VERSION 3.20)

if(NOT CAFEOS)
  message(FATAL_ERROR
    "This example must be configured with powerpc-eabi-cmake. "
    "See README.md for the build command.")
endif()

set(RUST_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/rust/Cargo.toml")
set(RUST_TARGET "${CMAKE_CURRENT_SOURCE_DIR}/rust/targets/powerpc-cafe-nintendo.json")
include("${CMAKE_SOURCE_DIR}/cmake/CafeEguiRust.cmake")
cafe_egui_add_rust_staticlib(
  wiiu_book_rust_build
  wiiu_book_rust
  libwiiu_book_demo.a
  "${RUST_MANIFEST}"
  "${RUST_TARGET}")

cafe_egui_add_executable(wiiu_book_demo wiiu_book_rust)
wut_create_wuhb(wiiu_book_demo
  NAME "Wii U Rust Book Demo"
  SHORTNAME "Rust Book Demo"
  AUTHOR "wiiu-book")
