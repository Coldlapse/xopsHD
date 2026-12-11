"""Upscale OpenXOPS textures with waifu2x-ncnn-vulkan.

Usage: python -I upscale_textures.py <game_dir> <waifu2x_exe> [ffmpeg]

Reads every .bmp/.dds under <game_dir>/data (and addon) and writes upscaled
copies to <game_dir>/hdtex/<same relative path>.  Originals are not touched.
The modded exe loads hdtex/<path> first when HDTexture=1 in config-openxops.ini.

 - textures whose longest side <= 128 px are upscaled 4x, others 2x
 - .bmp  -> 24-bit BMP
 - .dds  -> uncompressed A8R8G8B8 DDS (alpha kept)
"""
import os, sys, struct, subprocess, shutil, tempfile

game = os.path.abspath(sys.argv[1])
w2x = os.path.abspath(sys.argv[2])
ffmpeg = sys.argv[3] if len(sys.argv) > 3 else 'ffmpeg'
outroot = os.path.join(game, 'hdtex')


def img_size(path):
    with open(path, 'rb') as f:
        d = f.read(32)
    if path.lower().endswith('.bmp'):
        w, h = struct.unpack('<ii', d[18:26])
        return w, abs(h)
    h, w = struct.unpack('<II', d[12:20])
    return w, h


def run(cmd):
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if r.returncode != 0:
        raise RuntimeError(' '.join(cmd) + '\n' + r.stderr.decode('utf-8', 'replace')[-2000:])
    return r.stdout


def read_dds(path):
    """Decode an uncompressed (mask based) DDS top mip to BGRA bytes."""
    d = open(path, 'rb').read()
    h, w = struct.unpack('<II', d[12:20])
    bpp = struct.unpack('<I', d[88:92])[0]
    masks = struct.unpack('<IIII', d[92:108])
    pfflags = struct.unpack('<I', d[80:84])[0]
    if not (pfflags & 0x40):
        raise RuntimeError('unsupported DDS (compressed): ' + path)
    if not (pfflags & 0x1):
        masks = masks[:3] + (0,)
    step = bpp // 8
    px = d[128:128 + w * h * step]

    def chan(v, m):
        if m == 0:
            return 255
        sh = (m & -m).bit_length() - 1
        mx = m >> sh
        return ((v & m) >> sh) * 255 // mx

    out = bytearray(w * h * 4)
    fmt = {2: '<H', 4: '<I', 3: None}[step]
    for i in range(w * h):
        if fmt:
            v = struct.unpack_from(fmt, px, i * step)[0]
        else:
            v = px[i * 3] | (px[i * 3 + 1] << 8) | (px[i * 3 + 2] << 16)
        out[i * 4 + 0] = chan(v, masks[2])
        out[i * 4 + 1] = chan(v, masks[1])
        out[i * 4 + 2] = chan(v, masks[0])
        out[i * 4 + 3] = chan(v, masks[3])
    return w, h, bytes(out)


def write_dds(path, w, h, bgra):
    # DDSD_CAPS|HEIGHT|WIDTH|PITCH|PIXELFORMAT
    flags = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000
    hdr = struct.pack('<4sIIIIIII44x', b'DDS ', 124, flags, h, w, w * 4, 0, 0)
    # pixel format: DDPF_ALPHAPIXELS|DDPF_RGB, 32bit, masks R G B A
    pf = struct.pack('<II4sIIIII', 32, 0x41, b'\0\0\0\0', 32,
                     0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000)
    caps = struct.pack('<IIII4x', 0x1000, 0, 0, 0)
    with open(path, 'wb') as f:
        f.write(hdr + pf + caps + bgra)


def main():
    srcs = []
    for base in ('data', 'addon'):
        root = os.path.join(game, base)
        for dp, dn, fn in os.walk(root):
            for n in fn:
                if n.lower().endswith(('.bmp', '.dds')):
                    srcs.append(os.path.relpath(os.path.join(dp, n), game))
    tmp = tempfile.mkdtemp(prefix='xops_w2x_')
    jobs = {2: [], 4: []}
    try:
        for i, rel in enumerate(srcs):
            src = os.path.join(game, rel)
            w, h = img_size(src)
            scale = 4 if max(w, h) <= 128 else 2
            d = os.path.join(tmp, 'in%d' % scale)
            os.makedirs(d, exist_ok=True)
            png = os.path.join(d, '%05d.png' % i)
            if rel.lower().endswith('.dds'):
                dw, dh, bgra = read_dds(src)
                r = subprocess.run([ffmpeg, '-loglevel', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'bgra',
                                    '-s', '%dx%d' % (dw, dh), '-i', '-', '-pix_fmt', 'rgba', png],
                                   input=bgra, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
                if r.returncode != 0:
                    raise RuntimeError(r.stderr.decode('utf-8', 'replace'))
            else:
                run([ffmpeg, '-loglevel', 'error', '-y', '-i', src, '-pix_fmt', 'rgb24', png])
            jobs[scale].append((i, rel, w, h))
        for scale, lst in jobs.items():
            if not lst:
                continue
            ind = os.path.join(tmp, 'in%d' % scale)
            outd = os.path.join(tmp, 'out%d' % scale)
            os.makedirs(outd, exist_ok=True)
            print('waifu2x x%d: %d files' % (scale, len(lst)), flush=True)
            run([w2x, '-i', ind, '-o', outd, '-s', str(scale), '-n', '1', '-f', 'png',
                 '-m', os.path.join(os.path.dirname(w2x), 'models-cunet')])
            for i, rel, w, h in lst:
                png = os.path.join(outd, '%05d.png' % i)
                dst = os.path.join(outroot, rel)
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                if rel.lower().endswith('.bmp'):
                    run([ffmpeg, '-loglevel', 'error', '-y', '-i', png, '-pix_fmt', 'bgr24', dst])
                else:
                    raw = run([ffmpeg, '-loglevel', 'error', '-i', png, '-f', 'rawvideo', '-pix_fmt', 'bgra', '-'])
                    write_dds(dst, w * scale, h * scale, raw)
        print('done: %d textures -> %s' % (len(srcs), outroot))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    main()
