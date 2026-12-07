
opt_tests = get_option('tests'
    ).disable_auto_if(not is_developer_build
    ).require(have_libtaisei, error_message : 'Can not build tests for this platform')

if opt_tests.disabled()
    subdir_done()
endif

test_incdir = include_directories('.')

subdir('renderer')
subdir('i18n')

tests = []

if package_data
    tests += {
        'name' : 'zip_io',
        'deps' : [taisei_vfs_dep],
        'depends' : zip_targets,
        'args' : resources_build_dir,
    }
endif

if shader_transpiler_enabled
    tests += {
        'name' : 'shader_transpiler',
        'deps' : [taisei_shaderlib_dep, taisei_vfs_dep],
        'env' : {'TAISEI_RES_PATH' : resources_dir},
    }
endif

foreach tdict : tests
    test(tdict['name'], executable(
            tdict['name'], '@0@.c'.format(tdict['name']),
            dependencies : taisei_deps_linkwhole + tdict['deps'],
            include_directories : test_incdir,
            install : false,
            link_args : taisei_link_args,
        ),
        depends : tdict.get('depends', []),
        args :  tdict.get('args', []),
        env : tdict.get('env', {}),
        timeout : tdict.get('timeout', 30),
    )
endforeach

if have_taisei_exe
    test('basic_replay', taisei,
        args : ['-R', files('test-replay.tsr')],
        env : dev_env)
endif
