// =====================================================================
//  BILLS BOARD — printed frame for a 64x32 HUB75 LED panel
//  Parametric OpenSCAD. Default = Waveshare P4 64x32 (256 x 128 mm).
//  For a P3 panel set panel_w=192, panel_h=96 (prints in one piece).
//
//  Stack, front to back:
//    2 mm bezel face  ->  3 mm smoked acrylic  ->  LED panel  ->
//    electronics bay (Matrix Portal S3)  ->  3 mm back cover
//  Back cover has press-ribs that clamp the panel forward, so no
//  screws go into the panel itself (hole spacing varies by batch).
//
//  Render one part at a time: set `part` and press F6, export STL.
// =====================================================================

part = "assembly";   // assembly | bezel_left | bezel_right | bezel_full
                     // back_left | back_right | back_full | foot | test_corner

// ---------- MEASURE YOUR PANEL, then set these ----------
panel_w   = 256;     // P4 = 256, P3 = 192
panel_h   = 128;     // P4 = 128, P3 = 96
panel_t   = 14.5;    // LED face to back of plastic frame (NOT incl. magnets/posts)
bay_d     = 26;      // depth behind panel for Matrix Portal S3 (+ right-angle USB-C)
rib_extra = 4.5;     // extra press-rib length from test fits (6.25 was 1.75 mm too long)

// ---------- Materials ----------
acrylic_t = 3.0;     // smoked/tinted acrylic diffuser, cut to panel_w x panel_h
face_t    = 2.0;     // bezel face thickness
lip       = 1.2;     // how far the face overlaps the panel edge
wall      = 8;       // side wall thickness (room for M3 heat-set inserts)
back_t    = 3.0;     // back cover thickness
tol       = 0.5;     // pocket clearance per side
bed_max   = 250;     // largest part your printer can do (Bambu P1/X1/A1 = 256)

// ---------- Hardware ----------
insert_d  = 4.2;     // M3 heat-set insert hole (use 2.7 for self-tapping M3)
insert_h  = 6;
screw_d   = 3.4;     // M3 clearance
csk_d     = 6.4;     // countersink head
pin_d     = 3.2;     // alignment pin holes at the split (cut 3 mm rod / filament)

// ---------- Cable + buttons on back cover (adjust to your board position) ----------
usb_slot  = [22, 10];           // w x h of USB-C cable slot
usb_pos   = [0, -38];           // offset from back-cover centre (x, y), mm
btn_pos   = [[-30, 10], [-30, 2]]; // pen-press holes for the Matrix Portal UP/DOWN buttons
btn_d     = 4;

$fn = 40;
eps = 0.01;

// ---------- Derived ----------
pocket_w = panel_w + 2*tol;
pocket_h = panel_h + 2*tol;
ow = pocket_w + 2*wall;            // outer width
oh = pocket_h + 2*wall;            // outer height
od = face_t + acrylic_t + panel_t + bay_d;   // frame depth (without back cover)
z_panel_back = face_t + acrylic_t + panel_t;
split    = ow > bed_max;           // split the bezel in two halves?
seam_x   = ow/2;                   // bezel split line
bseam_x  = ow/2 + 30;              // back-cover split is offset 30 mm so it bridges the bezel seam
corner_r = 4;

echo(str("Outer size: ", ow, " x ", oh, " x ", od + back_t, " mm   split=", split));

// screw positions on the rear edge (x along top/bottom walls, y along side walls)
function rear_x_positions() =
    split ? [wall/2, ow*0.22, seam_x-14, bseam_x-12, bseam_x+12, ow*0.82, ow-wall/2]
          : [wall/2, ow*0.33, ow*0.67, ow-wall/2];
rear_y_positions = [oh/2];

// ---------------------------------------------------------------------
module rbox(w, h, d, r) {                    // rounded-corner box, origin at corner
    hull() for (x=[r, w-r], y=[r, h-r]) translate([x, y, 0]) cylinder(r=r, h=d);
}

module bezel_full() {
    difference() {
        rbox(ow, oh, od, corner_r);
        // viewing window
        translate([wall+tol+lip, wall+tol+lip, -eps])
            cube([panel_w-2*lip, panel_h-2*lip, face_t+2*eps]);
        // acrylic + panel + bay pocket (loaded from the back)
        translate([wall, wall, face_t])
            cube([pocket_w, pocket_h, od]);
        // heat-set insert holes in rear edge — top & bottom walls
        for (x = rear_x_positions(), y = [wall/2, oh-wall/2])
            translate([x, y, od-insert_h]) cylinder(d=insert_d, h=insert_h+eps);
        // side walls
        for (x = [wall/2, ow-wall/2], y = rear_y_positions)
            translate([x, y, od-insert_h]) cylinder(d=insert_d, h=insert_h+eps);
        // foot inserts in the bottom face
        for (x = [ow*0.25, ow*0.75], z = [od*0.3, od*0.75])
            translate([x, -eps, z]) rotate([-90,0,0]) cylinder(d=insert_d, h=insert_h);
        // subtle "chamfer" groove around the face for a finished look
        translate([0,0,-eps]) difference() {
            rbox(ow, oh, 0.6, corner_r);
            translate([1.2,1.2,-eps]) rbox(ow-2.4, oh-2.4, 1, corner_r-1);
        }
    }
}

// ---------- Sliding dovetail joint between the bezel halves ----------
// A dovetail tongue on the left half's top & bottom walls slides into a
// matching slot on the right half. It stops short of the front face so
// nothing shows from the front. Assemble by sliding the right half from
// the FRONT toward the BACK until it stops; a drop of glue is optional.
dt_neck  = 3.0;      // tongue width at the seam
dt_head  = 5.2;      // tongue width at its tip (wider = locks)
dt_len   = 5.0;      // how far the tongue sticks out past the seam
dt_front = face_t + 1.2;   // keep the joint this far back from the front face
dt_clear = 0.15;     // clearance per side in the slot (raise to 0.25 if tight)

module dovetail_2d(c=0) {   // profile in X-Y, origin at seam / wall centre
    polygon([[-0.01, -dt_neck/2 - c], [dt_len + c, -dt_head/2 - c],
             [dt_len + c,  dt_head/2 + c], [-0.01,  dt_neck/2 + c]]);
}

module dovetails(c=0, extra=0) {
    for (yc = [wall/2, oh - wall/2])
        translate([seam_x, yc, dt_front - (c > 0 ? 0.3 : 0)])
            linear_extrude(od - dt_front + extra + (c > 0 ? 0.3 : 0))
                dovetail_2d(c);
}

module bezel_half(side) {      // side = 0 left, 1 right
    if (side == 0) {
        union() {
            intersection() {
                bezel_full();
                translate([-1, -1, -1]) cube([seam_x + 1, oh + 2, od + 2]);
            }
            dovetails(0);                       // tongues
        }
    } else {
        difference() {
            intersection() {
                bezel_full();
                translate([seam_x, -1, -1]) cube([seam_x + 1, oh + 2, od + 2]);
            }
            dovetails(dt_clear, 1);             // slots, open at the back
        }
    }
}

// ---------------------------------------------------------------------
module back_full() {
    rib_len = bay_d - 0.4 + rib_extra;   // + rib_extra from test fit; foam tape optional
    difference() {
        union() {
            rbox(ow, oh, back_t, corner_r);
            // press ribs: reach forward to the panel's back rim, near the edges only
            for (x = [ow*0.12, ow*0.36, ow*0.72, ow*0.90], y = [wall+tol+3, oh-wall-tol-3-6])
                translate([x-6, y, -rib_len]) cube([12, 6, rib_len+eps]);
            // locating lip that drops just inside the walls
            translate([wall+tol, wall+tol, -2]) difference() {
                cube([pocket_w-2*tol, pocket_h-2*tol, 2+eps]);
                translate([2,2,-1]) cube([pocket_w-2*tol-4, pocket_h-2*tol-4, 4]);
            }
        }
        // countersunk screw holes matching the bezel inserts
        for (x = rear_x_positions(), y = [wall/2, oh-wall/2]) screw_hole(x, y);
        for (x = [wall/2, ow-wall/2], y = rear_y_positions) screw_hole(x, y);
        // vents: rows of slots in the top third (heat rises)
        for (i = [0:9]) for (j = [0:1])
            translate([ow*0.2 + i*(ow*0.6/9) - 1.5, oh*0.62 + j*14, -eps])
                hull() { cylinder(d=3, h=back_t+1); translate([0,10,0]) cylinder(d=3, h=back_t+1); }
        // USB-C cable slot
        translate([ow/2+usb_pos[0]-usb_slot[0]/2, oh/2+usb_pos[1]-usb_slot[1]/2, -eps])
            rbox(usb_slot[0], usb_slot[1], back_t+1, 2);
        // button access holes
        for (p = btn_pos) translate([ow/2+p[0], oh/2+p[1], -eps]) cylinder(d=btn_d, h=back_t+1);
        // keyhole hangers for wall/nail mounting
        for (x = [ow*0.25, ow*0.75]) translate([x, oh*0.80, -eps]) keyhole();
        // recessed label
        translate([ow/2, oh*0.30, back_t-0.6])
            linear_extrude(1) text("GO BILLS!", size=9, halign="center", valign="center",
                                   font="Liberation Sans:style=Bold");
    }
}

module screw_hole(x, y) {
    translate([x, y, -3]) cylinder(d=screw_d, h=back_t+6);
    translate([x, y, back_t-1.6]) cylinder(d1=screw_d, d2=csk_d, h=1.6+eps);
}

module keyhole() {
    cylinder(d=9, h=back_t+1);
    translate([-2.25, 0, 0]) cube([4.5, 9, back_t+1]);
}

module back_half(side) {
    intersection() {
        back_full();
        translate([side==0 ? -1 : bseam_x, -1, -bay_d-rib_extra-10]) cube([side==0 ? bseam_x+1 : ow-bseam_x+1, oh+2, bay_d+rib_extra+back_t+20]);
    }
}

// ---------------------------------------------------------------------
module foot() {            // screws under the bottom wall, sticks out behind for stability
    len = od + 40;
    difference() {
        hull() {
            translate([0,0,0]) cube([16, len, 3]);
            translate([0,0,0]) cube([16, od, 6]);
        }
        for (z = [od*0.3, od*0.75]) translate([8, z, -1]) {
            cylinder(d=screw_d, h=10);
            cylinder(d=csk_d, h=1.8);      // countersink from underneath
        }
    }
}

// small test print to dial in insert holes, lip and tolerance (~20 min)
module test_corner() {
    intersection() { bezel_full(); cube([40, 40, od]); }
}

// ---------------------------------------------------------------------
if (part == "assembly")     assembly_simple();
if (part == "bezel_full")   bezel_full();
if (part == "bezel_left")   bezel_half(0);
if (part == "bezel_right")  bezel_half(1);
// back parts are exported flipped (outer face on the bed, ribs up)
if (part == "back_full")    rotate([180,0,0]) back_full();
if (part == "back_left")    rotate([180,0,0]) back_half(0);
if (part == "back_right")   rotate([180,0,0]) back_half(1);
if (part == "foot")         foot();
if (part == "test_corner")  test_corner();

// Clean assembly view (front at z=0 facing -z)
module assembly_simple() {
    color("#103a8c") bezel_full();
    color("#1a1a1a", 0.85) translate([wall+tol, wall+tol, face_t]) cube([panel_w, panel_h, acrylic_t]);
    color("#c60c30") translate([0, 0, od]) back_full();
    color("#c60c30") for (x = [ow*0.25, ow*0.75])
        translate([x-8, 0, 0]) rotate([90,0,0]) foot();
}

// ---------- Dovetail test print ----------
// One tongue piece + three slot pieces at different clearances
// (0.15 / 0.20 / 0.25 mm per side, marked with 1 / 2 / 3 dots on the base).
// Slide a slot piece straight down over the tongue. Use the clearance of the
// one that slides on with firm hand pressure and doesn't wobble.
module dt_test_tongue(h=20, len=20, base=1.2, flange=4) {
    union() {
        translate([-len, 0, 0]) cube([len, wall, h]);                       // wall section
        translate([-len - flange, -flange, 0]) cube([len + flange, wall + 2*flange, base]); // base
        translate([0, wall/2, 0]) linear_extrude(h) dovetail_2d(0);        // tongue
    }
}
module dt_test_slot(c, dots, h=20, len=20, base=1.2, flange=4) {
    difference() {
        union() {
            cube([len, wall, h]);
            translate([0, -flange, 0]) cube([len + flange, wall + 2*flange, base]);
        }
        translate([0, wall/2, -1]) linear_extrude(h + 2) dovetail_2d(c);
        for (i = [0:dots-1])                                                 // clearance marker dots
            translate([len - 3 - i*3.5, -flange/2, base - 0.6]) cylinder(d=2, h=1);
    }
}
module dovetail_test() {
    dt_test_tongue();
    for (i = [0:2])
        translate([10 + i*32, 30, 0]) dt_test_slot([0.15, 0.20, 0.25][i], i + 1);
}
if (part == "dovetail_test") dovetail_test();
