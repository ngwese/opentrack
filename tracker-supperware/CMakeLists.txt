otr_module(tracker-supperware SOURCES third_party/rtmidi/RtMidi.cpp)

target_include_directories(${self} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rtmidi"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/supperware")

if(WIN32)
    target_compile_definitions(${self} PRIVATE __WINDOWS_MM__)
    target_link_libraries(${self} PRIVATE winmm)
elseif(APPLE)
    find_library(_coreaudio CoreAudio REQUIRED)
    find_library(_coremidi CoreMIDI REQUIRED)
    find_library(_corefoundation CoreFoundation REQUIRED)
    target_compile_definitions(${self} PRIVATE __MACOSX_CORE__)
    target_link_libraries(${self} PRIVATE ${_coreaudio} ${_coremidi} ${_corefoundation})
elseif(UNIX)
    target_compile_definitions(${self} PRIVATE __LINUX_ALSA__)
    target_link_libraries(${self} PRIVATE asound pthread)
endif()
