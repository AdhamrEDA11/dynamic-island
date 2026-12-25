# Warning settings shared by every first-party target.
#
# Vendored headers are included as SYSTEM directories, so MSVC's /external
# handling is not needed here: warnings from third_party stay silent while the
# project's own code is held to a high bar.

function(dynamic_island_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE
            /W4
            /permissive-
            /utf-8
            /Zc:__cplusplus
        )
        target_compile_options(${target} PRIVATE $<$<CONFIG:Release>:/O2>)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()
