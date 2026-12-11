#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
"""Rasterize Enoa's desktop symbols once, with antialiasing and an alpha mask."""
from pathlib import Path
import sys
from PIL import Image, ImageDraw

S = 4
palettes = [
    ("4d668f", "283654"), ("54b4f7", "2365a8"), ("9d8bd6", "5a4895"),
    ("46aeb7", "216971"), ("559fe8", "404896"), ("4f9a94", "2c526b"), ("758d9f", "34475c"), ("9c9bff", "4b3b96"), ("37bf9c", "176c63"), ("559fe8", "24447e"),
    ("6fcaff", "287cbd"), ("5fbce8", "285e9a"), ("bda6ff", "7056c2"), ("f3a5cf", "bc4b88"), ("a2b9cb", "465e79"),
]

def icon(index):
    top, bottom = (bytes.fromhex(c) for c in palettes[index])
    im = Image.new("RGB", (64*S, 64*S))
    d = ImageDraw.Draw(im)
    for y in range(im.height):
        color = tuple(int(a+(b-a)*y/(im.height-1)) for a,b in zip(top,bottom))
        d.line((0,y,im.width,y), fill=color)
    def points(coords):
        return [v*S for v in coords]
    def rect(box,r,color):
        d.rounded_rectangle(points(box),r*S,fill=color)
    def line(coords,width,color):
        d.line(points(coords),fill=color,width=width*S,joint="curve")
    def poly(coords,color):
        d.polygon(points(coords),fill=color)
    if index == 0:
        rect((8,13,56,52),5,"#1b2940"); rect((10,12,54,23),4,"#9eb1ce")
        rect((10,20,54,49),3,"#202d43")
        for x in (14,19,24): rect((x,15,x+2,17),1,"#425474")
        line((17,29,24,35,17,41),3,"#a1f2de"); line((29,41,40,41),3,"#ebf3ff")
    elif index == 1:
        rect((7,18,56,50),4,"#215b99")
        poly((8,24,8,17,12,14,26,14,32,20,54,20,56,23,56,45,8,45),"#94d8ff")
        rect((12,22,52,40),2,"#e6f5ff")
        poly((6,29,24,29,29,25,58,25,54,49,51,51,12,51,9,47),"#59b8f6")
        line((11,30,24,30,30,26,55,26),1,"#bce7ff"); line((39,44,48,44),2,"#246aa3")
    elif index == 2:
        for x,y in ((17,36),(32,24),(47,39)):
            rect((x-2,13,x+2,51),2,"#51467b")
            rect((x-2,13,x+2,y),2,"#e1d9ff")
            rect((x-6,y-4,x+6,y+5),4,"#4c406d"); rect((x-6,y-6,x+6,y+3),4,"#f1eaff")
    elif index == 3:
        for y,w in ((15,36),(29,27),(43,36)):
            poly((14,y,14+w,y,10+w,y+7,10,y+7), "#e8fffa" if y!=29 else "#9be9df")
    elif index == 4:
        d.ellipse(points((10,10,54,54)),fill="#223e72",outline="#d1f6ff",width=2*S)
        d.ellipse(points((22,11,42,53)),outline="#89d6ee",width=2*S)
        line((12,32,52,32),2,"#89d6ee"); line((16,21,48,21),1,"#89d6ee")
        poly((44,17,35,36,19,47,28,29),"#fff5ce"); poly((44,17,35,36,28,29),"#ffb25d")
    elif index == 5:  # Studio: editor window with code brackets and a project sidebar.
        rect((8,10,56,54),5,"#172a39")
        rect((10,12,54,21),3,"#b2d8d5")
        for x in (14,19,24): rect((x,15,x+2,17),1,"#517577")
        rect((11,23,23,51),2,"#345465")
        for y in (28,34,40): line((14,y,20,y),2,"#86c7c3")
        line((35,30,29,36,35,42),3,"#a5f4dd")
        line((44,30,50,36,44,42),3,"#a5f4dd")
        line((41,28,38,44),2,"#eaf6ff")
    elif index == 7:  # EnoaK: original dialogue and spark symbol
        rect((10,12,54,46),10,"#e8e8ff")
        poly((20,43,20,53,32,44),"#e8e8ff")
        for x in (22,32,42): d.ellipse(points((x-2,27,x+2,31)),fill="#544da6")
        poly((46,7,49,15,57,18,49,21,46,29,43,21,35,18,43,15),"#fff5ce")
    elif index == 8:  # Enoa Security: shield, no check mark implying active protection
        poly((32,8,52,16,50,37,44,47,32,56,20,47,14,37,12,16),"#ddfff4")
        poly((32,13,47,19,45,36,39,45,32,50,25,45,19,36,17,19),"#238879")
        line((32,22,32,35),4,"#e4fff8")
        d.ellipse(points((30,40,34,44)),fill="#e4fff8")
    elif index == 9:  # Task manager, original activity monitor
        rect((8,11,56,53),8,"#d7efff")
        rect((11,14,53,50),6,"#203f65")
        for y in (22,30,38): line((15,y,49,y),1,"#365c84")
        line((15,38,23,38,28,21,35,43,41,31,49,31),3,"#8ee8d7")
    elif index == 10:  # Document
        poly((15,7,39,7,51,19,51,56,15,56),"#2378b3")
        poly((17,6,38,6,50,18,50,53,17,53),"#e1f4ff")
        poly((38,6,38,18,50,18),"#75bce9")
        for y in (28,35,42): line((23,y,43,y),2,"#367da9")
    elif index == 11:  # Pictures
        rect((6,11,58,53),8,"#1b528e")
        rect((8,10,56,50),6,"#c9eeff")
        d.ellipse(points((36,16,45,25)),fill="#f3ce76")
        poly((10,43,23,26,34,37,43,30,54,43,54,48,10,48),"#439cab")
        poly((10,46,26,33,38,46,54,38,54,49,10,49),"#206da7")
    elif index == 12:  # Video
        rect((7,13,57,51),9,"#6246aa")
        rect((9,10,55,47),8,"#c2adff")
        poly((26,18,43,29,26,40),"#f9f4ff")
    elif index == 13:  # Music
        line((25,43,25,17,46,12,46,37),6,"#fff0f8")
        line((25,22,46,17),5,"#fff0f8")
        d.ellipse(points((11,36,29,50)),fill="#fff0f8")
        d.ellipse(points((33,30,50,44)),fill="#fff0f8")
    elif index == 14:  # System volume
        poly((13,14,51,14,60,40,4,40),"#e2edf6")
        rect((4,34,60,51),6,"#3d5a74")
        line((10,39,43,39),2,"#a5bacb")
        d.ellipse(points((48,39,55,46)),fill="#80e9c9")
    else:  # Recycle bin
        rect((15,18,49,53),5,"#273c50")
        poly((18,20,46,20,43,50,21,50),"#c9dce6")
        rect((13,14,51,21),3,"#edf7fa")
        rect((25,9,39,15),3,"#edf7fa")
        for x in (25,32,39): line((x,25,x,44),2,"#66879c")
    mask=Image.new("L",im.size)
    ImageDraw.Draw(mask).rounded_rectangle((0,0,im.width-1,im.height-1),15*S,fill=255)
    im.putalpha(mask)
    return im.resize((64,64),Image.Resampling.LANCZOS)

with Path(sys.argv[1]).open("w") as out:
    for i in range(len(palettes)):
        out.write("{\n")
        for y in range(64):
            if y==0: art=icon(i)
            row=[art.getpixel((x,y)) for x in range(64)]
            out.write(",".join(f"0x{a:02x}{r:02x}{g:02x}{b:02x}" for r,g,b,a in row)+",\n")
        out.write("},\n")
