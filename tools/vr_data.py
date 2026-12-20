# TASM2 Quest VR: the game data the port changes, made from the base APK's patch.obb at build time (build.py).
#  - text.pak / text.EN.lang: the touch screen's tutorial and help lines told the VR way (the game shows them at the
#    places it teaches each thing, so the VR hints come where the game's own did). Other languages keep their own.
#  - GameOptions_Android.json: the camera's field-of-view reduction off (a phone's saving: things at the edges of a
#    narrowed view are left out, and the headset sees far wider than a phone's screen).
#  - 0.6.9 (item L) the game's controller prompts (the tutorials', the HUD's, the pause menu's, the Welcome and Help pad
#    pictures) as Quest Touch ones naming what does each here (tools/touch_glyphs.py).
#  - session 62 (item L): Iphone5_Ingame.xxx, the base's main.obb's own with the skill card's press frame upright
#    (touch_glyphs.upright_skill_card: one matrix, 8 bytes), added to patch.obb (the game mounts it before main.obb).
#    1.0.0 (hud74): the same movie's spoken lines and tutorial prompts in larger letters (bigger_text), made for a phone held near.
#   python -I vr_data.py <patch.obb in> <patch.obb out> <the base APK (its assets/obb/main.obb is read)>
import json, re, struct, sys, zipfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import lang, obb, touch_glyphs

# UI section key -> the VR line. Kept short: the game's boxes were made for the touch lines' lengths.
# (0.6.4: jumping and swinging told so that it is true in both swing styles: in Physics a trigger never jumps)
# (0.6.5: a web is an open hand's trigger, told in those words: "thwip" was the gesture of 0.6.0 to 0.6.2)
TEXTS = {
    'UI/UI_HELP_MiniMap_Desc': 'Press Menu to check the MAP!',
    'UI/UI_HELP_Jump_Desc': 'A to Jump! Open hand: hold its trigger, then pull to Swing!',
    'UI/UI_HELP_WebAttack_Desc': 'Open hand: pull its trigger (or press B) for a web attack!',
    'UI/UI_HELP_MeleeAttack_Desc': 'Punch with a fist: jab, hook, uppercut (or X)!',
    'UI/UI_HELP_RangeAttack_Desc': 'Open hand: pull its trigger (or B) for a ranged attack / Keep it held to seal a stunned enemy!',
    'UI/UI_HELP_Dodge_Desc': 'Lean, or push a palm at them (or Y), to counterattack!',
    'UI/UI_Camera_Tip': 'TURN YOUR HEAD OR THE RIGHT STICK TO LOOK AROUND',
    'UI/UI_ART_TF': 'Punch Fast',
    'UI/UI_TUTO_fireweb': 'Open hand: pull its trigger (or press B) to shoot web',
    'UI/UI_TUTO_Walk': 'Use the left stick to move',
    'UI/UI_TUTO_Fight': 'Punch (or press X) to attack',
    'UI/UI_TUTO_Avoid': 'Lean or push a palm (or Y) to avoid an attack',
    'UI/UI_TUTO_Rotate': 'Use the right stick to turn',
    'UI/UI_TUTO_Jump': 'Press A to jump',
    'UI/UI_TUTO_Swing': 'Open hand: hold its trigger, then pull to web-sling',
    'UI/UI_TUTO_Dizzy': "Continuously attacking an enemy can stun them; after you stun an enemy, point an open hand at "
                        "them and hold its trigger (or hold B) to seal them in Spidey's web and get a combo reward.",
    'UI/UI_TUTO_Grapple': 'Open hand: pull its trigger (or press B) to grapple',
    # 0.6.7 (session 42) Tutorial_Move's first card (step 2, the game's Combat button: B; motion.cpp makes an open hand's trigger
    # B while it is up, pad_asks.h kTutWeb)
    'UI/UI_TUTO_Enter_Battle': 'Open hand: pull its trigger (or press B) to start battle',
    'UI/UI_TUTO_IGM': 'Press Menu to open the In-Game Menu',
    'UI/UI_TUTO_Waypoint': 'Tap the map to set a waypoint (point and pull the trigger)',
    'UI/UI_TUTO_Waypoint_End': 'Tap BACK (or press B) to return to the game',
    'UI/UI_TUTO_Camera_Tuto': 'Use the right stick to move the camera',
    'UI/UI_TUTO_Fly': 'Use the right stick to aim at the destination.',
    # 0.6.6 the photo tutorial's first card ("Tutorial.Tutorial_17" at tutorial steps 0x19/0x1a: notes/swarm/session35/
    # coverage/work/a1.ann.txt; the way in, pad_asks.h: Y let go with L2 held, the port's left stick click held) and the
    # controller's line of it
    'UI/UI_TUTO_CameraMission': 'Hold the left stick clicked and press Y to open the Camera',
    'PUB/Controller_UI_Tuto_Open_camera': 'Open the Camera (hold left stick click, Y)',
    # 0.6.6 (src/native/vr/web_lift.h): in both swing styles a web yanked down in the air pulls him up without the skill
    # too; each level pulls him up faster (Physics: the port's yank, x the game's StraightUp ratio; the game's own style:
    # its StraightUp at the level's speed)
    'SKILL/Skills_webleft_description_01': "Spidey's webs pull him up higher: in the air, yank a web above you down.",
    'SKILL/Skills_webleft_description_02': "Spidey's webs pull him up even higher: in the air, yank a web above you down.",
    'SKILL/Skills_webleft_description_03': "Increases how high a web above you pulls you when you yank it in the air.",
    # 0.6.5 the slingshot (src/native/vr/reach_prompts.h, option slingshot, first person); A works in every view
    'SKILL/Skills_webcatapult_description_01': 'Catapult from a launch point: pull both fists back to your chest and '
                                               'open them (or press A).',
    # with a controller (the port is one to the game) these show, each by its button's picture
    'PUB/Controller_UI_TUTO_fireweb': 'Open hand + trigger, or press: shoot web',
    'PUB/Controller_UI_TUTO_Fight': 'Punch or press: attack',
    'PUB/Controller_UI_TUTO_Avoid': 'Lean, palm or press: avoid',
    'PUB/Controller_UI_TUTO_Rotate': 'Turn the camera',
    'PUB/Controller_UI_TUTO_Jump': '[A] Jump',
    'PUB/Controller_UI_TUTO_Swing': '[Hold a trigger, pull that hand] Web-swing',
    'PUB/Controller_UI_TUTO_Jump_Swing': '[A] Jump\n [Hold a trigger, pull that hand] Web-swing',
    'PUB/Controller_UI_TUTO_Grapple': 'Open hand + trigger, or press: grapple',
    'PUB/Controller_UI_TUTO_Enter_Battle': 'Open hand + trigger, or press: start battle',
    # 0.6.11 (x68; video 0.6.10 at 23-25 s): one line on the pad pictures: Y's label is 36 px above B's, so a second line
    # of it ("head)") was printed over B's "Open hand + trigger,"
    'PUB/Controller_UI_Dodge': 'Dodge (or lean)',
    'PUB/Controller_UI_Special_Action': 'Special Action (right stick click)',
    'PUB/Controller_UI_Special_Combo': 'Special Combo (hold left stick click)',
    'PUB/Controller_UI_Skill_Tree': 'Skill Tree (in the menu)',
    'PUB/Controller_UI_Tuto_Combo1': 'Continuously attacking an enemy can stun them; get close to a dizzy enemy and hold an '
                                     'open hand\'s trigger, or hold ',
    'PUB/Controller_Press_Fast': 'Punch or press repeatedly',
    'PUB/Controller_Connect': 'Quest controllers ready!',
    'PUB/Controller_Disconnect': 'The Quest controllers were disconnected!',
    'MAIN_QUEST/Main_Quest_Alexsei_waves_tutorial01': 'Open hand: pull its trigger at Aleksei (or press B) to keep him in place with your web!',
    'TROPHY/Trophy_battle_description_11': "Defeat %s enemies by sealing them in Spidey's web (open hand: HOLD its trigger, or "
                                           "hold B, to seal).",
}

def patch_lang(data):
    secs = lang.parse(data)
    done = set()
    for sec in secs:
        name, keys, vals = sec[0], sec[1], sec[2]
        for i, k in enumerate(keys):
            full = name + '/' + k.decode('latin-1')
            if full in TEXTS:
                vals[i] = TEXTS[full].encode('utf-8'); done.add(full)
    missing = sorted(set(TEXTS) - done)
    if missing: raise SystemExit('vr_data: text keys not found: %s' % missing)
    out = lang.build(secs)
    back = lang.parse(out)
    if len(back) != len(secs): raise SystemExit('vr_data: the rebuilt text does not read back')
    return out, len(done)

def patch_options(text):
    n = 0
    def fov(m):
        nonlocal n; n += 1
        return m.group(1) + 'false'
    text = re.sub(r'("EnableFovReduction"\s*:\s*)true', fov, text)
    json.loads(text)  # still JSON
    if n == 0: raise SystemExit('vr_data: no EnableFovReduction in GameOptions_Android.json')
    return text, n

def patch_glyphs(by):
    """The controller prompt textures (touch_glyphs.TEXTURES) replaced in their paks; returns (pak, entry, data)."""
    done = []
    paks = {}
    for pak, entry, maker in touch_glyphs.TEXTURES:
        if pak not in paks:
            paks[pak] = obb.read_all(obb.content(by[pak]))
        found = [e for e in paks[pak][0] if e['name'] == entry]
        if len(found) != 1: raise SystemExit('vr_data: %s/%s not found once' % (pak, entry))
        cv, ops = maker(obb.content(found[0]))
        data = touch_glyphs.pvr_rgba(cv)
        obb.replace(found[0], data)
        done.append((pak, entry, data))
    for pak, (p_entries, p_eocd, p_tail) in paks.items():
        obb.replace(by[pak], obb.write_all(p_entries, p_eocd, p_tail))
    return done


# 1.0.0 (hud74; the owner's 0.6.10 videos: the subtitles and "Open hand + trigger...", "Punch or press: attack" tiny): the text
# fields of Iphone5_Ingame.xxx (DefineEditText) whose letters are made larger: the clip they are in, their size, the new one
# (the movie's pixels; it is 640 high, about 27 degrees of his view: 26 is a capital of 0.8 degrees, 36 of 1.1). The fields keep
# their width and place and wrap: the spoken lines have room for 4 lines, the pad's prompts for 4, the rest for 3.
BIG_TEXT = {1549: ('txt_living', 28, 38), 2061: ('Tutorial_Pub', 26, 36), 2064: ('Tutorial_Pub', 26, 36),
            2150: ('Tutorial_Pub', 26, 30), 1711: ('Tutorial', 26, 30), 1788: ('Tutorial_Pub', 26, 32),
            1809: ('Tutorial', 26, 32), 1600: ('PromptText', 26, 32)}

def _edit_height(b, q):
    """The offset of a DefineEditText's font height (twips, u16); q its body. The field must have a font."""
    import swf_read
    _, p = swf_read.rect(b, q + 2)
    f1, f2 = b[p], b[p + 1]
    if not f1 & 1 or f2 & 0x80: raise SystemExit('vr_data: a text field without its font number')
    return p + 4

def _fields(swf):
    """{text field: the names of the movie's clips (on its stage) it is in}."""
    import swf_read
    out = {}
    def walk(i, root, depth):
        t = swf.chars.get(i)
        if t is None or depth > 9: return
        if t[0] == 37: out.setdefault(i, set()).add(root)
        elif t[0] == 39:
            for ch in {x['ch'] for _, k, x in swf.sprite(i) if k == 'place' and 'ch' in x}: walk(ch, root, depth + 1)
    for c, q, l in swf.top:
        if c in (26, 70):
            x = swf_read.place(swf.b, q, l, c)
            if 'ch' in x: walk(x['ch'], x.get('name', ''), 0)
    return out

def text_sizes(data):
    """{text field: its letters' size in the movie's pixels}."""
    import swf_read
    s = swf_read.Swf(data); out = {}
    for i, (c, q, l) in s.chars.items():
        _, p = swf_read.rect(s.b, q + 2) if c == 37 else (0, 0)
        if c == 37 and s.b[p] & 1 and not s.b[p + 1] & 0x80: out[i] = struct.unpack_from('<H', s.b, p + 4)[0] / 20
    return out

def big_fields(swf):
    """(the spoken lines' fields, the prompts') of BIG_TEXT, each found in its clip."""
    at = _fields(swf)
    for i, (clip, _, _) in BIG_TEXT.items():
        if clip not in at.get(i, ()): raise SystemExit('vr_data: text field %d is not in %s (a new base: look again)' % (i, clip))
    lines = {i for i, (clip, _, _) in BIG_TEXT.items() if clip == 'txt_living'}
    return lines, set(BIG_TEXT) - lines

def bigger_text(data):
    """Iphone5_Ingame.xxx with the fields of BIG_TEXT in larger letters (their height and their text's own size="..");
    no length changes, every other byte kept."""
    import swf_read
    if data[:3] != b'FWS': raise SystemExit('vr_data: %s is not an uncompressed SWF' % touch_glyphs.INGAME)
    s = swf_read.Swf(data); big_fields(s)
    out = bytearray(data)
    for i, (_, was, now) in BIG_TEXT.items():
        _, q, l = s.chars[i]
        p = _edit_height(data, q)
        a = data.find(b'size="%d"' % was, p, q + l)
        if struct.unpack_from('<H', data, p)[0] != was * 20 or a < 0 or data.find(b'size="', a + 1, q + l) >= 0:
            raise SystemExit('vr_data: text field %d is not %d pixels once (a new base: look again)' % (i, was))
        struct.pack_into('<H', out, p, now * 20)
        out[a + 6:a + 8] = b'%d' % now
    return bytes(out)


def ingame_from(base_apk):
    """The base APK's main.obb's Iphone5_Ingame.xxx with the skill card upright (touch_glyphs.upright_skill_card) and the
    spoken lines and prompts in larger letters (bigger_text)."""
    with zipfile.ZipFile(base_apk) as apk, apk.open('assets/obb/main.obb') as main:
        return bigger_text(touch_glyphs.upright_skill_card(obb.read_entry(main, touch_glyphs.INGAME)))


def make(src, dst, base_apk):
    blob = Path(src).read_bytes()
    entries, eocd, tail = obb.read_all(blob)
    by = {e['name']: e for e in entries}
    tp = by['text.pak']
    t_entries, t_eocd, t_tail = obb.read_all(obb.content(tp))
    en = [e for e in t_entries if e['name'] == 'text.EN.lang'][0]
    new_lang, nt = patch_lang(obb.content(en))
    obb.replace(en, new_lang)
    obb.replace(tp, obb.write_all(t_entries, t_eocd, t_tail))
    go = by['GameOptions_Android.json']
    opts, nf = patch_options(obb.content(go).decode('utf-8'))
    obb.replace(go, opts.encode('utf-8'))
    glyphs = patch_glyphs(by)
    ingame = ingame_from(base_apk)
    if touch_glyphs.INGAME in by: raise SystemExit('vr_data: the base patch.obb has its own %s: look again' % touch_glyphs.INGAME)
    obb.add(entries, by['Iphone5_Loading.xxx'], touch_glyphs.INGAME, ingame)
    out = obb.write_all(entries, eocd, tail)
    # read back: every entry there, the changed ones as made, the rest as they were
    e2, _, _ = obb.read_all(out)
    if [e['name'] for e in e2] != [e['name'] for e in entries]: raise SystemExit('vr_data: entries differ')
    if obb.content([e for e in e2 if e['name'] == touch_glyphs.INGAME][0]) != ingame: raise SystemExit('vr_data: Ingame')
    t2, _, _ = obb.read_all(obb.content([e for e in e2 if e['name'] == 'text.pak'][0]))
    if obb.content([e for e in t2 if e['name'] == 'text.EN.lang'][0]) != new_lang: raise SystemExit('vr_data: text')
    for pak, entry, data in glyphs:
        p2, _, _ = obb.read_all(obb.content([e for e in e2 if e['name'] == pak][0]))
        if obb.content([e for e in p2 if e['name'] == entry][0]) != data: raise SystemExit('vr_data: %s' % entry)
    if len(out) == len(blob): raise SystemExit('vr_data: same size as the original (the setup would not copy it)')
    Path(dst).write_bytes(out)
    print('vr_data: %d texts, %d FOV settings, %d Touch prompt textures, %s (skill card upright, larger prompts); patch.obb %d -> %d bytes' %
          (nt, nf, len(glyphs), touch_glyphs.INGAME, len(blob), len(out)))

if __name__ == '__main__':
    make(sys.argv[1], sys.argv[2], sys.argv[3])
