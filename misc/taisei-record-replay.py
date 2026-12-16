#!/usr/bin/env python3

import argparse
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

FPS = 60

def main(argv):
    try:
        ncpu = len(os.sched_getaffinity(0))
    except AttributeError:
        ncpu = os.cpu_count() or 1

    ncpu = min(16, ncpu)

    def make_vf(pix_fmt, hwupload):
        vf = [
            'crop=trunc(iw/2)*2:trunc(ih/2)*2',
            'scale=out_color_matrix=bt709:out_range=tv',
            f'format={pix_fmt}',
            'setparams=color_primaries=bt709:color_trc=bt709:colorspace=bt709:range=tv',
        ]

        if hwupload:
            vf.append('hwupload')

        return ','.join(vf)

    ffmpeg_common_args = [
        '-g', f'{FPS // 2}',
    ]

    hw_profiles = {
        'h264-vaapi': {'hw': 'vaapi', 'args': [
            '-c:v', 'h264_vaapi', '-rc_mode', 'CQP', '-qp', '18', '-profile:v', 'high',
        ]},
        'hevc-vaapi': {'hw': 'vaapi', 'args': [
            '-c:v', 'hevc_vaapi', '-rc_mode', 'CQP', '-qp', '20', '-tag:v', 'hvc1',
        ]},
        'av1-vaapi': {'hw': 'vaapi', 'args': [
            '-c:v', 'av1_vaapi', '-rc_mode', 'CQP', '-global_quality', '80',
        ]},
        'h264-vulkan': {'hw': 'vulkan', 'args': [
            '-c:v', 'h264_vulkan', '-rc_mode', 'cqp', '-qp', '18', '-profile:v', 'high',
        ]},
        'hevc-vulkan': {'hw': 'vulkan', 'args': [
            '-c:v', 'hevc_vulkan', '-rc_mode', 'cqp', '-qp', '20', '-tag:v', 'hvc1',
        ]},
        'av1-vulkan': {'hw': 'vulkan', 'args': [
            '-c:v', 'av1_vulkan', '-rc_mode', 'cqp', '-qp', '80',
        ]},
        'h264-nvenc': {'args': [
            '-c:v', 'h264_nvenc', '-preset', 'p4', '-tune', 'hq', '-rc', 'constqp', '-qp', '18',
            '-bf', '2', '-profile:v', 'high',
        ]},
        'hevc-nvenc': {'args': [
            '-c:v', 'hevc_nvenc', '-preset', 'p4', '-tune', 'hq', '-rc', 'constqp', '-qp', '20',
            '-tag:v', 'hvc1',
        ]},
        'av1-nvenc': {'args': [
            '-c:v', 'av1_nvenc', '-preset', 'p4', '-tune', 'hq', '-rc', 'constqp', '-qp', '80',
        ]},
        'h264-qsv': {'pix_fmt': 'nv12', 'args': [
            '-c:v', 'h264_qsv', '-preset', 'faster', '-global_quality', '18', '-profile:v', 'high',
        ]},
        'hevc-qsv': {'pix_fmt': 'nv12', 'args': [
            '-c:v', 'hevc_qsv', '-preset', 'faster', '-global_quality', '20', '-tag:v', 'hvc1',
        ]},
        'av1-qsv': {'pix_fmt': 'nv12', 'args': [
            '-c:v', 'av1_qsv', '-preset', 'faster', '-global_quality', '80',
        ]},
    }

    ffmpeg_args = {
        'h264': [
            '-c:v', 'libx264',
            '-preset', 'veryslow',
            '-crf', '16',
            '-profile:v', 'high',
            '-bf', '2',
        ],
        'hevc': [
            '-c:v', 'libx265',
            '-preset', 'veryslow',
            '-crf', '18',
            '-threads', f'{ncpu}',
            '-tag:v', 'hvc1',
        ],
        'vp9': [
            '-c:v', 'libvpx-vp9',
            '-crf', '18',
            '-b:v', '0',
            '-deadline', 'good',
            '-cpu-used', '2',
            '-row-mt', '1',
            '-tile-rows', '2',
            '-tile-columns', '2',
            '-lag-in-frames', '25',
            '-auto-alt-ref', '1',
        ],
    }

    script_dir = Path(__file__).parent.resolve()
    neighbor_taisei = script_dir / 'taisei'
    taisei_exe = shutil.which(neighbor_taisei) or 'taisei'

    profiles = {name: {'args': a} for name, a in ffmpeg_args.items()} | hw_profiles

    p = argparse.ArgumentParser(description='Record a Taisei replay')

    p.add_argument('-T', '--taisei',
        help=f'Taisei executable to use (default: {neighbor_taisei} or taisei on PATH)',
        type=str,
        default=taisei_exe,
    )

    p.add_argument('-F', '--ffmpeg',
        help='FFmpeg executable to use (default: ffmpeg on PATH)',
        type=str,
        default='ffmpeg',
    )

    p.add_argument('-v', '--viewport',
        help='Record the viewport instead of the screen',
        action='store_true',
    )

    p.add_argument('-W', '--width',
        help='Game framebuffer width',
        type=int,
        default=0,
    )

    p.add_argument('-H', '--height',
        help='Game framebuffer height',
        type=int,
        default=0,
    )

    p.add_argument('-c', '--codec',
        help='Video codec to use',
        default='h264',
        type=str,
        action='store',
        choices=list(profiles),
    )

    p.add_argument('--hw-device',
        help='DRM render node vaapi or device index for vulkan profiles',
        type=str,
        default=None,
    )

    p.add_argument('replay',
        help='The replay file',
        type=Path,
    )

    p.add_argument('video',
        help='Path to the output video',
        type=Path,
    )

    args = p.parse_args()

    profile = profiles[args.codec]
    hw = profile.get('hw')
    ffmpeg_args = [
        '-vf', make_vf(profile.get('pix_fmt', 'nv12' if hw else 'yuv420p'), hwupload=bool(hw)),
    ] + ffmpeg_common_args + profile['args']

    # Global options, must go before the input
    ffmpeg_hw_args = []

    if hw == 'vaapi':
        ffmpeg_hw_args = [
            '-init_hw_device', f'vaapi=hw:{args.hw_device or "/dev/dri/renderD128"}',
            '-filter_hw_device', 'hw',
        ]
    elif hw == 'vulkan':
        ffmpeg_hw_args = [
            '-init_hw_device', f'vulkan=hw:{args.hw_device}' if args.hw_device else 'vulkan=hw',
            '-filter_hw_device', 'hw',
        ]

    if args.width <= 0 and args.height <= 0:
        args.width = 1600

    out_final: Path = args.video.resolve()
    out_temp = out_final.with_name('._temp.' + out_final.name)

    with tempfile.TemporaryDirectory(prefix='taisei-framedump-') as td:
        def run(cmd, *args, **kwargs):
            print("RUN:", cmd)
            return subprocess.run(cmd, *args, **kwargs)

        pcm_path = Path(td) / 'pcm'
        audio_bitrate = 96

        ffmpeg_cmd = [
            args.ffmpeg,
            '-hide_banner',
            '-y',
        ] + ffmpeg_hw_args + [
            '-f', 'pam_pipe',
            '-frame_size', '1048576',
            '-framerate', f'{FPS}',
            '-i', 'pipe:0',
            '-threads', str(ncpu),
        ] + ffmpeg_args + [
            '-movflags', '+faststart',
            out_final,
        ]

        print("RUN:", ffmpeg_cmd)
        with subprocess.Popen(ffmpeg_cmd, stdin=subprocess.PIPE) as ffmpeg:
            env = os.environ | {
                'SDL_AUDIODRIVER': 'dummy',
                'SDL_VIDEODRIVER': 'offscreen',
                'TAISEI_FRAMEDUMP_STREAM': '-',  # this selects stdout
                'TAISEI_FRAMEDUMP_SOURCE': 'viewport' if args.viewport else 'screen',
                'TAISEI_LOGLVLS_STDOUT': '-a',  # stdout is the video stream, don't corrupt it
                'TAISEI_LOGLVLS_STDERR': '+a',
                'TAISEI_AUDIO_DUMP_FILE': str(Path(td) / 'pcm'),
                'TAISEI_AUDIO_NO_OUTPUT': '1',
            }

            default_overrides = {
                'TAISEI_LOGLVLS_CONSOLE': '-di'
            }

            for k, v in default_overrides.items():
                if k not in env:
                    env[k] = v

            run([
                args.taisei,
                '-f1',
                '-r', args.replay,
                '--width', str(args.width),
                '--height', str(args.height),
            ],
            check=True,
            stdout=ffmpeg.stdin,
            env=env)

        assert ffmpeg.returncode == 0

        out_final.replace(out_temp)

        ffmpeg_cmd = [
            args.ffmpeg,
            '-hide_banner',
            '-y',
            '-i', out_temp,
            '-f', 'f32le',
            '-ar', '48000',
            '-ac', '2',
            '-i', pcm_path,
            '-map', '0:v',
            '-map', '1:a',
            '-c:v', 'copy',
            '-c:a', 'libopus',
            '-b:a', f'{audio_bitrate}k',
            '-movflags', '+faststart',
            out_final,
        ]

        run(ffmpeg_cmd, check=True)
        out_temp.unlink()


if __name__ == '__main__':
    import sys
    sys.exit(main(sys.argv))
