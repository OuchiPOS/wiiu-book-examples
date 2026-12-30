find_program(CARGO_EXECUTABLE cargo REQUIRED)

set(CAFE_EGUI_RUST_TARGET_DIR "${CMAKE_BINARY_DIR}/cafe-egui-rust-target")
set(CAFE_EGUI_STD_SYSROOT "${CAFE_EGUI_RUST_TARGET_DIR}/cafe-sysroot")
set(CAFE_EGUI_STD_STAMP "${CAFE_EGUI_STD_SYSROOT}/.cafe-std-ready")

if(NOT TARGET cafe_egui_std_overlay)
  add_custom_command(
    OUTPUT "${CAFE_EGUI_STD_STAMP}"
    COMMAND "${CMAKE_SOURCE_DIR}/scripts/prepare-cafe-std.sh"
            "${CAFE_EGUI_STD_SYSROOT}"
    DEPENDS
      "${CMAKE_SOURCE_DIR}/scripts/prepare-cafe-std.sh"
      "${CMAKE_SOURCE_DIR}/cmake/cafe-std.patch"
      "${CMAKE_SOURCE_DIR}/03-hybrid-sdl/rust/Cargo.toml"
      "${CMAKE_SOURCE_DIR}/03-hybrid-sdl/rust/Cargo.lock"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMENT "Preparing the shared Cafe std source overlay"
    VERBATIM)
  add_custom_target(cafe_egui_std_overlay DEPENDS "${CAFE_EGUI_STD_STAMP}")
endif()

function(cafe_egui_add_rust_staticlib build_target imported_target crate_filename manifest target_json)
  cmake_parse_arguments(ARG "" "" "CARGO_ENV;CARGO_ARGS;DEPENDS" ${ARGN})
  get_filename_component(crate_dir "${manifest}" DIRECTORY)
  set(lockfile "${crate_dir}/Cargo.lock")
  set(staticlib
      "${CAFE_EGUI_RUST_TARGET_DIR}/powerpc-cafe-nintendo/release/${crate_filename}")

  file(GLOB_RECURSE crate_sources CONFIGURE_DEPENDS "${crate_dir}/src/*.rs")
  file(GLOB_RECURSE shared_egui_sources CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/common/egui/rust/*.rs")

  add_custom_command(
    OUTPUT "${staticlib}"
    COMMAND "${CMAKE_COMMAND}" -E env
            "CARGO_TARGET_DIR=${CAFE_EGUI_RUST_TARGET_DIR}"
            "CAFE_RUST_SYSROOT=${CAFE_EGUI_STD_SYSROOT}"
            "RUSTC_WRAPPER=${CMAKE_SOURCE_DIR}/scripts/rustc-cafe-std-wrapper.sh"
            ${ARG_CARGO_ENV}
            "${CARGO_EXECUTABLE}" build
            --manifest-path "${manifest}"
            --locked
            ${ARG_CARGO_ARGS}
            --release
            --target "${target_json}"
            -Zjson-target-spec
            -Zbuild-std=std,panic_abort
            -Zbuild-std-features=compiler-builtins-mem
    DEPENDS
      cafe_egui_std_overlay
      "${CAFE_EGUI_STD_STAMP}"
      "${manifest}"
      "${lockfile}"
      "${target_json}"
      ${crate_sources}
      ${shared_egui_sources}
      ${ARG_DEPENDS}
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMENT "Building ${build_target} with the shared Cafe egui backend"
    VERBATIM)

  add_custom_target(${build_target} DEPENDS "${staticlib}")
  add_dependencies(${build_target} cafe_egui_std_overlay)
  add_library(${imported_target} STATIC IMPORTED GLOBAL)
  set_target_properties(${imported_target} PROPERTIES IMPORTED_LOCATION "${staticlib}")
endfunction()

function(cafe_egui_add_executable target rust_lib)
  set(COMMON_EGUI_DIR "${CMAKE_SOURCE_DIR}/common/egui")
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(WIIU_SDL REQUIRED sdl2)
  add_executable(${target}
    "${COMMON_EGUI_DIR}/source/main.c"
    "${COMMON_EGUI_DIR}/source/platform_sdl.c")
  add_dependencies(${target} ${rust_lib}_build)

  target_compile_features(${target} PRIVATE c_std_11)
  target_compile_options(${target} PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    ${WIIU_SDL_CFLAGS_OTHER})
  target_include_directories(${target} PRIVATE
    "${COMMON_EGUI_DIR}/include"
    ${WIIU_SDL_INCLUDE_DIRS})
  target_link_directories(${target} PRIVATE
    ${WIIU_SDL_STATIC_LIBRARY_DIRS})
  target_link_options(${target} PRIVATE
    "-Wl,-T,${CMAKE_SOURCE_DIR}/cmake/wiiu-rust-sections.ld"
    ${WIIU_SDL_STATIC_LDFLAGS_OTHER})
  target_link_libraries(${target} PRIVATE
    ${rust_lib}
    ${WIIU_SDL_STATIC_LIBRARIES})

  wut_create_rpx(${target})
endfunction()
