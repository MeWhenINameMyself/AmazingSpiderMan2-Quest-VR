# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the packaged prompt pixels, SWF sampling and the native live swap."""
import os, struct, subprocess, sys, tempfile, zipfile, zlib
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import obb, swf_read, vr_data, touch_glyphs as g


def entries(blob):
    return {e['name']: obb.content(e) for e in obb.read_all(blob)[0]}


def prompts(apk, patch_data):
    with apk.open('assets/obb/main.obb') as main, patch.object(obb, 'open', return_value=main, create=True):
        _, files = obb.entries('main')
        for name, bid, count in [('Ingame',5,27), ('Igm',2,13), ('Option',1,2), ('SkillTree',6,3), ('Controller',1,3)]:
            key = 'Iphone5_' + name + '.xxx'
            if key in patch_data:
                data = patch_data[key]
            else:
                e = next(e for e in files if e['name'] == key)
                main.seek(obb.data_offset(main, e['lho']))
                data = main.read(e['csize'])
            areas = swf_read.bitmap_rects(swf_read.Swf(data), bid)
            assert len(areas) == count, name
            # Non-button fills: brush strokes, frame and copyright.
            preserved = [(-173,-1,-21,483), (778,5,819,477), (748,506,844,1008),
                         (753,1,865,13), (503,19,583,51), (503,1,751,17)]
            for i, box in areas:
                a,b,c,d = box
                assert box in preserved or any(x<=a and y<=b and c<=r and d<=s+1
                    for x,y,r,s in g.CLEARED+[g.HELP_PAD]), (name,i,box)
    assert len(g.ENDS) == 16 and set(g.ENDS) == set(g.BADGES)


def crop(px, rect):
    x,y,r,s = rect
    return b''.join(px[(j*1024+x)*4:(j*1024+r)*4] for j in range(y,s))


def check(tmp, maker, original, pvr):
    src = g.read_split(original)
    w = src.w
    assert w == src.h and len(pvr) == 52+w*w*4
    assert struct.unpack_from('<7I', pvr) == (52,w,w,0,18,w*w*4,32)
    assert pvr[44:48] == b'PVR!'
    src.px, old = bytearray(pvr[52:]), src.px
    assert src.px != old and any(src.px[3::4])
    if maker == g.make_generic:
        assert w == 512  # (session 62: signed too, its badges swap with Left-handed)
    ops = g.read_sign(src.px,w,w)
    assert ops, maker
    left = g.left_handed(src,ops)
    regions = [(848,1023,1024,1024)]
    if maker == g.make_button_atlas:
        regions += [g.grown(r) for r in g.CLEARED] + [g.HELP_PAD]
        regions += [g.grown((x,y,x+a,y+b)) for x,y,_,_,a,b in ops if x>=848]
        for name in g.FACES:
            target = name[0].translate(str.maketrans('ABXY','XYAB'))+name[1:]
            face = crop(src.px,g.face_slot(name))
            assert face == crop(left.px,g.face_slot(target))
            assert face != crop(left.px,g.face_slot(name))
            if len(name)==1:
                assert all(abs(r-b)<40 for r,b,a in zip(face[::4],face[2::4],face[3::4]) if a)
        for r in g.CLEARED:
            assert sum(crop(src.px,r)[3::4]) == sum(crop(src.px,g.grown(r))[3::4]), r
    elif maker == g.make_generic:
        regions = [(0,0,w,w)]  # all ours
        assert len(ops) == len(g.BADGES_LH)
        for name, frm in g.BADGES_LH.items():  # each left-handed badge = the right-handed one it names
            d, s = g.badge_box(g.GENERIC_FRAME, name), g.badge_box(g.GENERIC_FRAME, frm)
            dx = lambda px, b: b''.join(px[(j*w+b[0])*4:(j*w+b[2])*4] for j in range(b[1], b[3]))
            assert dx(left.px, d) == dx(src.px, s) and (dx(src.px, d) != dx(src.px, s) or name in ('R1',)), name
    else:
        regions += [(0,0,497,22),(0,22,501,482)]
    for x,y,r,s in regions:
        for j in range(y,s):
            sl = slice((j*w+x)*4,(j*w+r)*4)
            old[sl] = src.px[sl]
    assert old == src.px, (maker, next(divmod(i//4,w) for i,(a,b) in enumerate(zip(old,src.px)) if a!=b))
    # Valid CRC, impossible source position.
    bad = src.px.copy()
    raw = g.MAGIC + struct.pack('<7H',1,w,0,0,0,1,1)
    for i,v in enumerate(raw+struct.pack('<I',zlib.crc32(raw))):
        bad[((w-1)*w+g.sig_x(w)+i//3)*4+i%3] = v
    paths = [tmp/n for n in ['src','left','bad']]
    for path,data in zip(paths,[src.px,left.px,bad]):
        path.write_bytes(data)
    subprocess.run([tmp/'glyph.exe',*paths],check=True)


controls = (ROOT/'assets/controls.txt').read_text('utf8')
for _,_,row in g.MEANING.values():
    assert row in controls, row
motion = (ROOT/'src/native/vr/motion.cpp').read_text('utf8')
for index,expr in [(14,'a_game'),(15,'(x_is || m_x.on(now))'),(13,'c.y'),(16,'!in.menus && (c.b'),(17,'c.menu'),
                   (1,'click[0]'),(2,'r2'),(9,'m_a_skill')]:
    assert f'out.value[{index}] = {expr}' in motion
assert 'x_is = c.x || (b_blow && c.b);' in motion  # (item 103: X, and B's blow for him who has no webs)
assert 'c.a = c.x;' in motion and '"touch_glyphs.py"' in (ROOT/'tools/build.py').read_text('utf8')
with tempfile.TemporaryDirectory() as folder:
    tmp = Path(folder)
    with zipfile.ZipFile(os.getenv('TASM2_BASE_APK','D:/Downloads/revived-1.12/TASM2Revived.apk')) as apk:
        data = apk.read('assets/obb/patch.obb')
        before = entries(data)
        prompts(apk,before)
    subprocess.run(['C:/Program Files/LLVM/bin/clang++.exe','-std=c++20','-I',ROOT/'src/native',
                    ROOT/'tests/touch_glyphs_test.cpp','-o',tmp/'glyph.exe'],check=True)
    (tmp/'orig').write_bytes(data)
    vr_data.make(tmp/'orig',tmp/'patched',os.getenv('TASM2_BASE_APK','D:/Downloads/revived-1.12/TASM2Revived.apk'))
    after_list = [e['name'] for e in obb.read_all((tmp/'patched').read_bytes())[0]]
    after = entries((tmp/'patched').read_bytes())
    assert set(after) == set(before) | {g.INGAME} and g.INGAME not in before
    assert [k.lower() for k in after_list] == sorted(k.lower() for k in after_list)  # the game's name order
    assert {k for k in before if before[k]!=after[k]} == {'text.pak','GameOptions_Android.json','NAPng.pak','gfxIphone5.pak'}
    # session 62 (item L): the skill card (Tutorial_19) press frame upright, nothing else of Iphone5_Ingame.xxx changed
    with zipfile.ZipFile(os.getenv('TASM2_BASE_APK','D:/Downloads/revived-1.12/TASM2Revived.apk')) as apk:
        with apk.open('assets/obb/main.obb') as main:
            ingame0 = obb.read_entry(main, g.INGAME)
        prompts(apk, after)  # the cells the patched SWF samples: all still drawn ones
    ingame = after[g.INGAME]
    m, mb = g.skill_card_place(ingame)
    upright = g.upright_skill_card(ingame0)
    assert len(upright) == len(ingame0) and [i for i in range(len(upright)) if upright[i] != ingame0[i]] and \
        all(m <= i < m + 8 for i in range(len(upright)) if upright[i] != ingame0[i])
    assert ingame == vr_data.bigger_text(upright) and len(ingame) == len(upright)  # 1.0.0 (hud74; tools/test_hud_look.py)
    s0, s1 = swf_read.Swf(ingame0), swf_read.Swf(ingame)
    def placements(s, ch):
        return [(sid, f, x['depth'], x['m']) for sid, (c, q, l) in sorted(s.chars.items()) if c == 39
                for f, k, x in s.sprite(sid) if k == 'place' and x.get('ch') == ch and 'm' in x]
    turned = lambda mt: abs(mt[1]) > 0.5 or abs(mt[2]) > 0.5
    small0, small1 = placements(s0, 2090), placements(s1, 2090)
    assert [p[:3] for p in small0] == [p[:3] for p in small1]
    assert [p[:3] for p in small0 if turned(p[3])] == [(2146, 5, 1)]  # the one turned placement before
    assert not any(turned(p[3]) for p in small1 if p[0] == 2146)      # upright now
    sx, r0, r1, sy, tx, ty = [p for p in small1 if p[:3] == (2146, 5, 1)][0][3]
    o = [p for p in small0 if p[:3] == (2146, 5, 1)][0][3]
    assert r0 == r1 == 0 and (tx, ty) == (o[4], o[5]) and abs(sx - abs(o[2])) < 1e-4 and abs(sy - abs(o[1])) < 1e-4
    assert placements(s0, 2086) == placements(s1, 2086)  # the big cell: as it was (drawn turned back, rotated_face)
    for sid in s0.chars:
        if s0.chars[sid][0] == 39 and sid != 2146:
            assert s0.sprite(sid) == s1.sprite(sid), sid
    try:
        g.upright_skill_card(ingame)  # twice: refused (not the known matrix)
        raise AssertionError('upright twice')
    except SystemExit:
        pass
    for pak in {p for p,_,_ in g.TEXTURES}:
        a,b = entries(before[pak]), entries(after[pak])
        assert a.keys()==b.keys()
        assert {k for k in a if a[k]!=b[k]} == {k for p,k,_ in g.TEXTURES if p==pak}
        for p,k,maker in g.TEXTURES:
            if p==pak:
                check(tmp,maker,a[k],b[k])
print('PASS Touch prompts, SWF cells, textures and live swaps')
