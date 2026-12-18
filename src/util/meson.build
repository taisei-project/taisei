
util_deps = []

util_src = files(
    'assert.c',
    'crap.c',
    'env.c',
    'geometry.c',
    'io.c',
    'kvparser.c',
    'miscmath.c',
    'pathutil.c',
    'random.c',
    'rectpack.c',
    'sort_r.c',
    'strbuf.c',
    'stringops.c',
)

if is_developer_build
    util_src += files('debug.c')
endif

if dep_crypto.found()
    util_src += files('sha256_openssl.c')
    util_deps += dep_crypto
else
    util_src += files('sha256.c')
endif

subdir('riff')
util_src += riff_src
