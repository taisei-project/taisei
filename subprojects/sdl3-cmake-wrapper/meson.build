project('sdl3-cmake-wrapper')

cmake = import('cmake')
sdl3_options = cmake.subproject_options()
sdl3_options.set_install(false)
sdl3_options.add_cmake_defines({
    'SDL_DISABLE_INSTALL': true,
    'SDL_DISABLE_UNINSTALL': true,
    'SDL_RENDER': false,
    'SDL_POWER': false,
    'SDL_HAPTIC': false,
    'SDL_SENSOR': false,
    'SDL_EXAMPLES': false,
    'SDL_TESTS': false,
    'SDL_SHARED': false,
    'SDL_STATIC': true,
    'CMAKE_POSITION_INDEPENDENT_CODE' : get_option('b_staticpic'),
})

dawn_cmake_dir = get_option('dawn_cmake_dir')
if dawn_cmake_dir != ''
    sdl3_options.add_cmake_defines({'Dawn_DIR': dawn_cmake_dir})
endif

dawn_root_dir = get_option('dawn_root_dir')
if dawn_root_dir != ''
    sdl3_options.add_cmake_defines({'Dawn_ROOT': dawn_root_dir})
endif

passthrough_toggles = [
    'alsa',
    'pipewire',
    'pthreads',
    'pulseaudio',
    'system_iconv',
    'wayland',
    'x11',
]

foreach toggle : passthrough_toggles
    opt = get_option(toggle)

    if not opt.auto()
        sdl3_options.add_cmake_defines({ 'SDL_@0@'.format(toggle.to_upper()) : opt.enabled() })
    endif
endforeach

if host_machine.system() == 'emscripten'
    sdl3_options.add_cmake_defines({ 'EMSCRIPTEN' : true })
endif

sdl3_subproject = cmake.subproject('sdl3', options : sdl3_options)
sdl3_dep = sdl3_subproject.dependency('SDL3-static')

if host_machine.system() == 'darwin'
    # Workaround for https://github.com/mesonbuild/meson/issues/12622
    # Taken from SDL's CMake output
    frameworks = [
        'AudioToolbox',
        'AVFoundation',
        'Carbon',
        'Cocoa',
        'CoreAudio',
        'CoreMedia',
        'CoreVideo',
        'ForceFeedback',
        'Foundation',
        'GameController',
        'IOKit',
        'Metal',
        'QuartzCore',
    ]

    weak_frameworks = [
        'CoreHaptics',
        'UniformTypeIdentifiers',
    ]

    sdl3_link_args = []

    foreach f : frameworks
        sdl3_link_args += ['-framework', f]
    endforeach

    foreach f : weak_frameworks
        sdl3_link_args += ['-Wl,-weak_framework,' + f]
    endforeach

    sdl3_dep = declare_dependency(
        dependencies : sdl3_dep,
        link_args : sdl3_link_args,
        version : sdl3_dep.version(),
    )
endif
