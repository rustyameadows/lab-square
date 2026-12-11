"""Qualia tabletop enclosure, rounded case with broad USB-side controls. All dimensions in mm.

Run with CadQuery 2.8: python qualia_side_buttons.py [destination.step]
The STEP contains separate enclosure parts, hardware and simplified fit references.
+Z is the viewing face. The USB edge is -X. The LCD tail leaves the +X edge.
Sources:
  https://cdn-shop.adafruit.com/product-files/5795/Specification_TL040HDS20-B1502A_20221208.pdf (pp. 4, 15)
  https://github.com/adafruit/Adafruit-Qualia-S3-RGB666-PCB (board outline, holes and footprints)
  https://github.com/adafruit/Adafruit_CAD_Parts/tree/main/5800%20Qualia%20ESP32-S3 (interface heights)
  https://www.e-switch.com/product/tl3330-series-smt-right-angle-tactile-switch/ (switch travel)
Open fit questions: actual flex fold and contact seating, cable overmold size, switch travel,
soft pad compression and printed pilot fit. The flex is a routing envelope.
"""
import math
import sys
from dataclasses import dataclass
from pathlib import Path

import cadquery as cq

# Envelope and fits. Keep the assembled panel's active area on the origin.
WIDTH = 92.0
HEIGHT = 14.0
CORNER = 5.4
WALL = 1.6
TRAY_TOP = 1.70
# V1's 1.70 mm pilots were too tight with the owner's M2 machine screws.
PILOT_D = 1.90
PILOT_ENTRY_D = 2.30
PILOT_LEAD = 0.40
SLIDE_CLEARANCE = 0.30
BUTTON_GAP = 0.14
BUTTON_STROKE = 0.55  # 0.14 mm free play + up to 0.40 mm specified switch travel
SOFT_PAD = 0.35
PCB_BACK = 10.0
PCB_THICK = 1.57
SCREEN_FACE = HEIGHT - 1.08
PANEL_T = 1.46
PANEL_BACK = SCREEN_FACE - PANEL_T
ACTIVE = 71.93
PANEL_W, PANEL_H = 74.83, 78.98
PANEL_X = (PANEL_H - ACTIVE) / 2 - 1.45
TAIL_EDGE = PANEL_X + PANEL_H / 2
TAIL_Y = 0.125
FPC_Z = PCB_BACK - 2.78          # nominal connector insertion plane
FLEX_Z = PANEL_BACK + 0.10
FOLD_R = (FLEX_Z - FPC_Z) / 2
FLEX_LENGTH = 25.67
FPC_INSERT = 3.1                 # first-pass seated contact engagement
# Fit adjustment from the first physical assembly. The reference ribbon's
# illustrated reach follows the board; its actual free length is unmeasured.
BOARD_SHIFT_TOWARD_USB = 3.00
NOMINAL_TIP_X = TAIL_EDGE - (FLEX_LENGTH - math.pi * FOLD_R)
TIP_X = NOMINAL_TIP_X - BOARD_SHIFT_TOWARD_USB
BOARD_X = TIP_X - (56.306 - FPC_INSERT)
BOARD_Y = TAIL_Y + 26.289
LEFT = -WIDTH/2
SWITCH_Z = PCB_BACK - 3.32
USB_Z = PCB_BACK - 3.165
SHELL_SCREWS = [(x, y) for x in (-40.6, 40.6) for y in (-40.9, 40.9)]
# PCB holes per Eagle layout. Two diagonal holes take screws, two take locating pins.
MOUNTS = [(17.78, 10.795, True), (54.61, 41.91, True),
          (17.78, 41.91, False), (54.61, 10.795, False)]
BUTTONS = [('Reset',38.100,-0.437), ('Up',28.321,-0.945), ('Down',18.542,-1.072)]
LCD_PADS = [(x,y) for x in (-24,24) for y in (-36.8,36.8)]
# The USB opening grows asymmetrically to preserve the web around the adjacent
# closed Down opening. Dimensions are in the assembled case coordinate system.
USB_Y = BOARD_Y - 8.255
USB_WIDTH = 18.0
USB_LOW_Y = USB_Y - 7.70
USB_HIGH_Y = USB_LOW_Y + USB_WIDTH
USB_TOP = USB_Z + 4.90
USB_CORNER = 1.60
USB_INNER_END = BOARD_X - 0.35
USB_FILL_END = PANEL_X - PANEL_H/2 - 0.55
# Y coordinates in the assembled USB-side wall. The switch noses stay at
# their measured PCB coordinates. Each cap slides parallel to the X axis.
@dataclass(frozen=True)
class Slider:
    face_y: float
    runner_y: float
    runner_width: float

SLIDERS = {
    'Down': Slider(2.0, 3.7, 7.4),
    'Up': Slider(-12.6, -10.5, 8.1),
    'Reset': Slider(-24.5, -22.5, 4.8),
}
PILL_WIDTH, PILL_HEIGHT = 12.0, 7.5
PILL_Z = HEIGHT / 2
CROWN_HEIGHT, CROWN_RADIUS = 1.15, 28.0
GUIDE_GAP = 0.32
GUIDE_END = BOARD_X - 4.30
FLANGE_X = LEFT + WALL + 0.12
FLANGE_LENGTH = 1.60
CONTACT_WIDTH = 3.60
# Colors used for design review, independent of material choice.
IVORY, BASE, BUTTON = '#E0D8C8', '#615E58', '#515652'

def box(x, y, z, w, d, h):
    return cq.Workplane('XY').box(w, d, h, centered=(True,True,False)).translate((x,y,z))

def rounded(x, y, z, w, d, h, radius):
    return box(x,y,z,w,d,h).edges('|Z').fillet(radius)

def cylinder(x, y, z, diameter, height):
    return cq.Workplane('XY').circle(diameter/2).extrude(height).translate((x,y,z))

def cone(x, y, z, d0, d1, height):
    return cq.Workplane(obj=cq.Solid.makeCone(d0/2, d1/2, height, cq.Vector(x,y,z)))

def side_slot(x0, x1, y, z, w, h, r):
    return (cq.Workplane('YZ').rect(w,h).extrude(x1-x0).edges('|X').fillet(r)
            .translate((x0,y,z)))

def side_pin(x0, x1, y, z, d):
    return cq.Workplane('YZ').circle(d/2).extrude(x1-x0).translate((x0,y,z))

def drill_from_bottom(x,y):
    return cylinder(x,y,-0.2,2.30,2.3).union(cone(x,y,-0.01,4.55,2.30,1.125))

def world_xy(x,y):
    return BOARD_X+x, BOARD_Y-y

def usb_notch():
    # The lower corner rounds are below both case parts, giving a fully open
    # rear/bottom edge. Only the two upper corner radii appear at the mouth.
    low_z = -3.0
    return side_slot(LEFT-1, USB_INNER_END, (USB_LOW_Y+USB_HIGH_Y)/2,
                     (USB_TOP+low_z)/2, USB_WIDTH, USB_TOP-low_z, USB_CORNER)

def key_base(name):
    return SWITCH_Z - 1.04 if name == 'Reset' else PILL_Z - PILL_HEIGHT / 2

def side_pill(x0, x1, y, z, width, height):
    # Exact stadium in the side wall, with two semicircular ends.
    return (cq.Workplane('YZ').slot2D(width, height).extrude(x1-x0)
            .translate((x0,y,z)))

def domed_face(name, y):
    face = side_pill(LEFT-2, FLANGE_X+0.10, y, PILL_Z, PILL_WIDTH, PILL_HEIGHT)
    sphere = (cq.Workplane('XY').sphere(CROWN_RADIUS)
              .translate((LEFT+CROWN_RADIUS-CROWN_HEIGHT, y, PILL_Z)))
    face = face.intersect(sphere)
    rim = [edge for edge in face.val().Edges() if edge.BoundingBox().xmax < LEFT]
    face = face.newObject(rim).fillet(0.32)
    # Rounded-bottom channels cut into the dome. Their ends fade into the face.
    marks = (0,) if name == 'Down' else (-1.55,1.55)
    for offset in marks:
        x = LEFT-CROWN_HEIGHT-0.26
        radius, half_length = 0.70, 1.48
        tool = cylinder(x,y+offset,PILL_Z-half_length,2*radius,2*half_length)
        for z in (PILL_Z-half_length,PILL_Z+half_length):
            tool = tool.union(cq.Workplane('XY').sphere(radius).translate((x,y+offset,z)))
        face = face.cut(tool)
    return face

def pocket_shell():
    outside = rounded(0,0,0,WIDTH,WIDTH,HEIGHT,CORNER)
    outside = outside.edges('>Z').fillet(1.20).edges('<Z').fillet(0.55)
    inner = WIDTH-2*WALL
    cavity = rounded(0,0,-1,inner,inner,HEIGHT-0.88+1,CORNER-WALL)
    window = rounded(0,0,HEIGHT-1.25,72.85,72.85,2.0,0.55)
    shell = outside.cut(cavity).cut(window)
    # Restrict the bevel operation to the four inner lines and corner arcs.
    aperture_edges = [e for e in shell.edges('>Z').vals()
                      if max(abs(e.Center().x),abs(e.Center().y)) < 38]
    shell = shell.newObject(aperture_edges).chamfer(0.32)
    # Short fences reference the metal carrier. The broad ribbon end stays open.
    for y in (-1,1):
        for x in (-23,22):
            shell = shell.union(box(x, y*(PANEL_W/2+0.35+0.65),PANEL_BACK-0.30,12,1.3,2.05))
    for x in (PANEL_X-PANEL_H/2,TAIL_EDGE):
        direction = -1 if x < 0 else 1
        for y in (-28,28):
            shell = shell.union(box(x+direction*1.0,y,PANEL_BACK-0.30,1.3,7,2.05))
    # A shallow internal shoulder registers the back tray.
    ledge = rounded(0,0,TRAY_TOP,inner+0.2,inner+0.2,0.90,CORNER-WALL)
    ledge = ledge.cut(rounded(0,0,TRAY_TOP-0.1,inner-2.6,inner-2.6,1.1,CORNER-WALL-1.3))
    shell = shell.union(ledge)
    for x,y in SHELL_SCREWS:
        boss = cylinder(x,y,TRAY_TOP,5.6,HEIGHT-0.74-TRAY_TOP)
        pilot = cylinder(x,y,TRAY_TOP-0.05,PILOT_D,7.05)
        lead = cone(x,y,TRAY_TOP,PILOT_ENTRY_D,PILOT_D,PILOT_LEAD)
        shell = shell.union(boss).cut(pilot.union(lead))
    # Back only the roof of the USB cut down to the inside of the screen-side
    # bezel in the face-down print. Stop short of the LCD insertion envelope.
    start = LEFT + WALL - 0.18
    z0 = USB_TOP - USB_CORNER
    roof_fill = box((start+USB_FILL_END)/2, (USB_LOW_Y+USB_HIGH_Y)/2, z0,
                    USB_FILL_END-start, USB_WIDTH, HEIGHT-0.85-z0)
    shell = shell.union(roof_fill).cut(usb_notch())
    for name, slider in SLIDERS.items():
        if name == 'Reset':
            bore = side_pin(LEFT-1, LEFT+WALL+0.4, slider.face_y, SWITCH_Z, 2.55)
        else:
            bore = side_pill(LEFT-1, LEFT+WALL+0.4, slider.face_y, PILL_Z,
                             PILL_WIDTH+2*SLIDE_CLEARANCE, PILL_HEIGHT+2*SLIDE_CLEARANCE)
        shell = shell.cut(bore)
    return shell

def rear_tray():
    width = WIDTH-2*(WALL+0.22)
    tray = rounded(0,0,0.05,width,width,TRAY_TOP-0.05,CORNER-WALL-0.22)
    for x,y in SHELL_SCREWS:
        tray = tray.cut(drill_from_bottom(x,y))
    for ex,ey,with_screw in MOUNTS:
        x,y = world_xy(ex,ey)
        seat = PCB_BACK-PCB_THICK
        tray = tray.union(cone(x,y,TRAY_TOP-0.13,4.5,3.8,seat-TRAY_TOP+0.13))
        if with_screw:
            pilot = cylinder(x,y,2.6,PILOT_D,seat-2.6+0.1)
            lead = cone(x,y,seat-PILOT_LEAD,PILOT_D,PILOT_ENTRY_D,PILOT_LEAD)
            tray = tray.cut(pilot.union(lead))
        else:
            tray = tray.union(cylinder(x,y,seat-0.05,2.15,1.22))
    # Slender supports terminate under the LCD rim. Compressible strips on these
    # and the upper lip take up panel thickness variation without central pressure.
    for x,y in LCD_PADS:
        tray = tray.union(rounded(x,y,TRAY_TOP-0.10,10,1.75,PANEL_BACK-SOFT_PAD-TRAY_TOP+0.10,0.45))
    bx,by=world_xy(22.733,7.62)
    tray = tray.cut(cylinder(bx,by,-0.1,2.25,2.3))   # Boot0 tool access from below
    for name, slider in SLIDERS.items():
        # Two parallel bearing faces guide the solid shoe. Their front ends
        # also stop the flange after the specified switch stroke.
        x0 = FLANGE_X + FLANGE_LENGTH + BUTTON_STROKE
        length = GUIDE_END - x0
        cx = (x0+GUIDE_END)/2
        width = slider.runner_width + 2*GUIDE_GAP
        floor = key_base(name)-GUIDE_GAP
        top = SWITCH_Z+2.65
        outer = box(cx,slider.runner_y,TRAY_TOP-0.10,length,width+2*1.25,top-TRAY_TOP+0.10)
        channel = box(cx,slider.runner_y,floor,length+0.2,width,top-floor+0.2)
        # Flare the entry at the open top to help the tray seat over all three keys.
        flare = (cq.Workplane('XY', origin=(cx,slider.runner_y,top-0.65))
                 .rect(length+0.3, width).workplane(offset=0.75)
                 .rect(length+0.3, width+1.50).loft())
        tray = tray.union(outer.cut(channel).cut(flare))
    return tray.cut(usb_notch())

def plunger(name,ey,actuator_x):
    slider = SLIDERS[name]
    y = BOARD_Y-ey
    bottom = key_base(name)
    if name == 'Reset':
        cap = side_pin(LEFT+0.70,FLANGE_X+0.1,slider.face_y,SWITCH_Z,2.08)
        shoulder_top = SWITCH_Z+2.90
    else:
        cap = domed_face(name, slider.face_y)
        shoulder_top = PILL_Z+PILL_HEIGHT/2+1.05
    # One contiguous flat underside supports the shoe, tip and shoulder in print.
    # The upper shoulder retains the large face even at the ends of the oval.
    half = slider.runner_width/2
    lo, hi = slider.runner_y-half, slider.runner_y+half
    flange_lo = min(slider.face_y-1.45, lo-1.15)
    flange_hi = max(slider.face_y+1.45, hi+1.15)
    flange = rounded(FLANGE_X+FLANGE_LENGTH/2,(flange_lo+flange_hi)/2,bottom,
                     FLANGE_LENGTH,flange_hi-flange_lo,shoulder_top-bottom,0.25)
    tip = BOARD_X + actuator_x - BUTTON_GAP
    front = FLANGE_X+FLANGE_LENGTH-0.30
    elbow = GUIDE_END+0.55
    end_half = CONTACT_WIDTH/2
    outline = [(front,lo),(elbow,lo),(tip-0.68,y-end_half),(tip,y-end_half),
               (tip,y+end_half),(tip-0.68,y+end_half),(elbow,hi),(front,hi)]
    shoe = (cq.Workplane('XY').polyline(outline).close().extrude(SWITCH_Z+1.45-bottom)
            .translate((0,0,bottom)).edges('|Z').fillet(0.17))
    shoe = shoe.edges('<Z').chamfer(0.12)
    return cap.union(flange).union(shoe)

def pcb_seat_washer(x,y):
    # Flat face against FR4. The small printed washer receives the cone of
    # the countersunk head so there is no wedging load in the PCB hole.
    washer=cylinder(x,y,PCB_BACK,5.0,1.16)
    bore=cylinder(x,y,PCB_BACK-0.1,2.22,1.5)
    csink=cone(x,y,PCB_BACK+0.14,2.22,4.30,1.04)
    return washer.cut(bore.union(csink))

def reference_screw(x,y,z,flipped=False):
    # Simple unthreaded fit reference for an M2 x 8 overall-length flat head.
    item=cone(0,0,0,3.90,2.0,0.95).union(cylinder(0,0,0.94,2.0,7.06))
    cross=box(0,0,-0.03,2.35,0.40,0.26).union(box(0,0,-0.03,0.40,2.35,0.26))
    item=item.cut(cross)
    if flipped:
        item=item.rotate((0,0,0),(1,0,0),180)
    return item.translate((x,y,z))

def cable_envelope():
    # Constant thickness is schematic. The wider root occupies the reserved bay.
    r=FOLD_R; root=TAIL_EDGE; mid=(FLEX_Z+FPC_Z)/2
    def arc(radius):
        return [(root+radius*math.sin(i*math.pi/40),mid+radius*math.cos(i*math.pi/40)) for i in range(41)]
    def strip(points,w):
        return cq.Workplane('XZ').polyline(points).close().extrude(w).translate((0,TAIL_Y+w/2,0))
    curve=strip(arc(r+0.12)+list(reversed(arc(r))),34.0)
    wide_len=12.0-math.pi*r
    wide=box(root-wide_len/2,TAIL_Y,FPC_Z-0.12,wide_len,34,0.12)
    narrow=box((TIP_X+root-wide_len)/2,TAIL_Y,FPC_Z-0.12,root-wide_len-TIP_X+0.04,20.5,0.12)
    stiffener=box(TIP_X+2.25,TAIL_Y,FPC_Z-0.30,4.50,20.5,0.18)
    return curve.union(wide).union(narrow).union(stiffener)

@dataclass
class Part:
    name: str
    solid: cq.Workplane
    color: str
    group: str

def build():
    parts=[]
    def add(name,solid,color,group):
        parts.append(Part(name,solid,color,group))
    add('Front shell',pocket_shell(),IVORY,'shell')
    add('Rear tray',rear_tray(),BASE,'tray')
    for name,ey,ax in BUTTONS:
        add(name+' plunger',plunger(name,ey,ax),BUTTON,'controls')
    for j,(ex,ey,fixed) in enumerate(MOUNTS):
        if fixed:
            x,y=world_xy(ex,ey)
            add(f'PCB seat washer {j+1}',pcb_seat_washer(x,y),BASE,'hardware')
            add(f'PCB screw {j+1}',reference_screw(x,y,PCB_BACK+1.12,True),'#818584','hardware')
    for i,(x,y) in enumerate(SHELL_SCREWS,1):
        add(f'Case screw {i}',reference_screw(x,y,0.12),'#777B78','screws')
    for i,(x,y) in enumerate(LCD_PADS,1):
        add(f'Lower rim pad {i}',rounded(x,y,PANEL_BACK-SOFT_PAD,9.5,1.4,SOFT_PAD,0.4),'#686861','pads')
        add(f'Upper rim pad {i}',rounded(x,y,SCREEN_FACE,9.5,0.74,HEIGHT-0.88-SCREEN_FACE,0.25),'#686861','upperpads')
    add('LCD module',rounded(PANEL_X,0,PANEL_BACK,PANEL_H,PANEL_W,PANEL_T,0.22),'#222827','lcd')
    add('Active pixels',rounded(0,0,SCREEN_FACE,ACTIVE,ACTIVE,0.012,0.08),'#17414A','screen')
    add('Display flex envelope',cable_envelope(),'#B77842','flex')
    # Lightweight references in the portable file. The physical switch and USB
    # mating faces use coordinates from the component STEP, not just pad centers.
    pcb=rounded(BOARD_X+57.15/2,BOARD_Y-44.45/2,PCB_BACK-PCB_THICK,57.15,44.45,PCB_THICK,2.54)
    for ex,ey,_ in MOUNTS:
        x,y=world_xy(ex,ey)
        pcb=pcb.cut(cylinder(x,y,PCB_BACK-PCB_THICK-0.1,2.50,PCB_THICK+0.2))
    add('Qualia PCB reference',pcb,'#244941','pcb')
    def component(name,x0,x1,y0,y1,z0,z1,color):
        x,y=world_xy((x0+x1)/2,(y0+y1)/2)
        add(name,box(x,y,PCB_BACK-z1,x1-x0,y1-y0,z1-z0),color,'pcb')
    component('ESP32 module',25.29,43.29,18.482,43.982,1.57,2.37,'#243632')
    component('RF shield',26.49,42.29,19.532,37.132,2.37,4.82,'#A9ABA5')
    component('Capacitor envelope',5.342,12.692,13.606,20.176,1.57,7.211,'#625E58')
    component('JST peripheral connector',43.945,53.845,0.082,7.682,1.57,6.37,'#CECCBB')
    component('STEMMA QT',8.43,14.43,0.573,5.523,1.57,4.53,'#AEAA9D')
    component('Boot0',21.733,23.733,6.62,8.62,1.57,3.47,'#C3BDAF')
    # Open mouth on the FPC reference receives the seated flex.
    fpc=box(BOARD_X+53.751,TAIL_Y,PCB_BACK-3.62,5.11,25.43,2.05)
    fpc=fpc.cut(box((TIP_X+BOARD_X+56.5)/2,TAIL_Y,FPC_Z-0.34,BOARD_X+56.5-TIP_X+0.12,20.8,0.5))
    add('40 pin FPC socket',fpc,'#89877E','pcb')
    for name,ey,ax in BUTTONS:
        component(name+' switch body',ax+1.05,ax+4.40,ey-3.35,ey+3.35,1.57,5.07,'#97988E')
        component(name+' switch tip',ax,ax+1.05,ey-1.48,ey+1.48,2.57,4.07,'#40433C')
    y=BOARD_Y-8.255; port=BOARD_X+0.03
    usb=side_slot(port,port+7.0,y,USB_Z,8.94,3.21,1.38)
    usb=usb.cut(side_slot(port-0.02,port+5.7,y,USB_Z,8.32,2.62,1.10))
    add('USB-C receptacle',usb,'#ACAEA7','pcb')
    add('USB-C tongue',side_slot(port+0.7,port+5.9,y,USB_Z,6.4,0.60,0.24),'#454944','pcb')
    return parts

def assembly(parts):
    model=cq.Assembly(name='Qualia rounded tabletop enclosure')
    for part in parts:
        rgb=tuple(int(part.color[i:i+2],16)/255 for i in (1,3,5))
        model.add(part.solid,name=part.name,color=cq.Color(*rgb))
    return model

if __name__=='__main__':
    out=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).with_suffix('.step')
    assembly(build()).export(str(out))
