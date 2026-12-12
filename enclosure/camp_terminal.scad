// Camp of Coffee attendance terminal - prototype enclosure, version 2 (2026-12-06)
// Fits the hardware as built: Arduino Mega 2560, full-size breadboard with the ESP32 on it,
// 4.0" SPI TFT (ILI9488), RC522 RFID, AS608 fingerprint, microSD module, buzzer. No RTC.
// Units: millimetres. Open in OpenSCAD, pick `part`, press F6 (Render), then File > Export > STL.
// Assembly axes: x = right (seen from the front), y = up, z = toward the user.
// Values marked MEASURE are estimates from photos/typical modules: check them with calipers first.

$fn = 48;

/* [Render] */
part = "assembly"; // [assembly, shell, lid, stand]
show_modules = true; // grey placeholder boards in the assembly view only

/* [Enclosure] */
W = 200;          // outer width  (fits a 220 x 220 mm bed)
H = 200;          // outer height
D = 72;           // outer depth including lid
wall = 3;
floor_t = 2.5;    // back wall thickness
lid_t = 3;        // front panel thickness
corner_r = 6;
fit = 0.4;        // clearance around modules
shell_h = D - lid_t;

boss_inset = 8;
boss_d = 9;
screw_pilot_d = 2.5;   // M3 self-tapping into printed plastic
screw_clear_d = 3.4;
csk_d = 6.8;
boss_pos = [[boss_inset, boss_inset], [W - boss_inset, boss_inset],
            [boss_inset, H - boss_inset], [W - boss_inset, H - boss_inset]];

/* [Arduino Mega 2560] official outline and holes; USB-B / DC jack edge faces the left wall */
mega_l = 101.6;
mega_w = 53.34;
mega_x0 = 10;
mega_y0 = 14;          // 2 mm clear of the lower-left screw boss
mega_standoff_h = 6;
mega_holes = [[13.97, 2.54], [15.24, 50.8], [66.04, 7.62],
              [66.04, 35.56], [90.17, 50.8], [96.52, 2.54]];
mega_pcb_top = floor_t + mega_standoff_h + 1.6;

/* [Breadboard 830 holes, ESP32 plugged into it] */
bb_l = 163;            // seller drawing, 2026-12-06
bb_w = 55;             // seller drawing, 2026-12-06
bb_h = 10;             // seller drawing, 2026-12-06 (without the ESP32)
bb_fit = 2;            // seller states +/-5 %, so the frame is roomier than other parts
bb_cx = W / 2;
bb_cy = 148;
esp_usb_z = floor_t + bb_h + 12;  // ESP32 micro-USB height above the floor; MEASURE

/* [microSD module] card slot faces the right wall */
sd_l = 42;             // MEASURE
sd_w = 24;             // MEASURE
sd_cy = 32;
sd_x0 = W - wall - 0.3 - sd_l;

/* [Buzzer] mounted on the top wall, sound through a grill */
bz_d = 31;             // body diameter without the ears; MEASURE
bz_cx = 40;
bz_cz = 36;

/* [4.0 inch SPI TFT 480x320, touch version] landscape, J2 pin header on the left */
tft_l = 108.1;         // seller drawing, 2026-12-06
tft_w = 61.1;          // seller drawing, 2026-12-06
tft_cx = 72;           // screen top-left, fingerprint window to its right (time clock layout)
tft_cy = 150;
tft_hole_inset = 3.0;  // MEASURE
tft_view_l = 83.52;
tft_view_w = 55.68;
tft_view_dx = 2.8;     // active area offset away from J2; MEASURE
tft_glass_h = 5.0;     // PCB front to glass front; touch version is thicker; MEASURE

/* [RC522 RFID] flat (back) side against the panel, under the screen */
rc_l = 60;             // MEASURE
rc_w = 39.5;           // MEASURE
rc_cx = 72;
rc_cy = 70;
rc_skin = 1.2;         // plastic left between card and antenna

/* [AS608 fingerprint] plain box, no ears: 45 x 23.5 x 20.5 mm (seller drawing, 2026-12-06).
   Stands upright in the right column, beside the screen, sloped glass end DOWN.
   The front opening is an upright (portrait) rounded rectangle over the glass, like a time clock. */
fp_l = 45;             // body length (vertical, along y)
fp_w = 23.5;           // body width (horizontal, along x)
fp_body_h = 20.5;      // depth into the case
fp_cx = 162;
fp_cy = 117;           // opening centre at y 110: right of the screen, lower than it (time clock layout)
fp_hole_w = 19;        // upright opening, width (narrower than the 23.5 body)
fp_hole_h = 28;        // upright opening, height
fp_hole_dy = -7;       // opening centre below the body centre, so the glass at the lower end is inside; MEASURE
fp_well = 6;           // recessed well: the sensor sits this far behind the panel (finger pocket = lid_t + fp_well deep)
fp_well_r = 3;         // corner radius of the opening
fp_face_chamfer = 1.5; // soft outer edge of the opening


/* [Desk stand] */
tilt = 20;             // degrees the terminal leans back
stand_w = 140;         // narrower than the case so the side ports stay free
stand_base_t = 4;
stand_lip_t = 4;
stand_back_h = 35;
stand_front_h = 10;    // stays below the front-panel labels

// ---------------------------------------------------------------- helpers

module rrect(w, h, r) { offset(r = r) offset(delta = -r) square([w, h]); }

module rect_prism(cx, cy, l, w, z0, h) {
    translate([cx - l / 2, cy - w / 2, z0]) cube([l, w, h]);
}

// Straight cut through the lid with a small outward chamfer on the face.
module chamfered_window(cx, cy, l, w, c) {
    rect_prism(cx, cy, l, w, shell_h - 1, lid_t + 2);
    hull() {
        rect_prism(cx, cy, l, w, D - c, 0.01);
        rect_prism(cx, cy, l + 2 * c, w + 2 * c, D, 1);
    }
}

// ---------------------------------------------------------------- shell

// Low frame that keeps the breadboard in place (its own adhesive back holds it down).
module breadboard_frame() {
    difference() {
        rect_prism(bb_cx, bb_cy, bb_l + 2 * bb_fit + 3.2, bb_w + 2 * bb_fit + 3.2, 0, floor_t + 3);
        rect_prism(bb_cx, bb_cy, bb_l + 2 * bb_fit, bb_w + 2 * bb_fit, floor_t - 0.01, 10);
        // gaps for wires leaving the breadboard on the long sides
        for (dx = [-50, 0, 50]) for (s = [-1, 1])
            rect_prism(bb_cx + dx, bb_cy + s * (bb_w / 2 + bb_fit + 1.6), 24, 6, floor_t - 0.01, 10);
    }
}

// Two guide rails; the ends stay open for header pins and the SD slot.
module module_rails(x0, l, cy, w) {
    for (y = [cy - w / 2 - fit - 1.2, cy + w / 2 + fit])
        translate([x0, y, 0]) cube([l, 1.2, floor_t + 3]);
}

module buzzer_ring() {
    translate([bz_cx, H - wall - 2, bz_cz]) rotate([-90, 0, 0]) difference() {
        cylinder(d = bz_d + 2 * fit + 3.2, h = 2.1);
        translate([0, 0, -1]) cylinder(d = bz_d + 2 * fit, h = 4);
    }
}

module wall_cutouts() {
    jack_cz = mega_pcb_top + 5.5;
    // Mega USB-B, left wall
    translate([-1, mega_y0 + 38.1 - 7, jack_cz - 6.5]) cube([wall + 2, 14, 13]);
    // Mega DC jack: wide enough for the plug body to pass the wall
    translate([-1, mega_y0 + 7.6 - 7.5, jack_cz - 7.5]) cube([wall + 2, 15, 15]);
    // spare cable entry (power), left wall
    translate([-1, 95, 22]) rotate([0, 90, 0]) cylinder(d = 10, h = wall + 2);
    // ESP32 micro-USB, right wall: long slot so the ESP32 can sit anywhere near the right end
    translate([W - wall - 1, bb_cy - bb_w / 2 + 4, esp_usb_z - 7]) cube([wall + 2, bb_w - 8, 14]);
    // microSD slot with a finger scoop on the outside
    translate([W - wall - 1, sd_cy - 8, floor_t + 0.5]) cube([wall + 2, 16, 6.5]);
    translate([W - 1.6, sd_cy, floor_t + 4]) rotate([0, 90, 0]) cylinder(d = 20, h = 3);
    // buzzer grill, top wall
    for (dx = [-10 : 5 : 10], dz = [-10 : 5 : 10])
        if (dx * dx + dz * dz <= 121)
            translate([bz_cx + dx, H - wall - 1, bz_cz + dz])
                rotate([-90, 0, 0]) cylinder(d = 2.5, h = wall + 2);
}

module vents() {
    for (i = [0 : 7]) translate([80 + i * 12, H - wall - 1, 22]) cube([3, wall + 2, 26]);
    for (i = [0 : 4]) translate([-1, 120 + i * 12, 30]) cube([wall + 2, 3, 24]);
}

// Wall mounting: screw head enters the round hole, case slides down.
module keyholes() {
    for (x = [50, W - 50]) translate([x, 92, -1]) {
        cylinder(d = 9, h = floor_t + 2);
        translate([-2.25, 0, 0]) cube([4.5, 12, floor_t + 2]);
        translate([0, 12, 0]) cylinder(d = 4.5, h = floor_t + 2);
    }
}

module shell() {
    difference() {
        union() {
            difference() {
                linear_extrude(shell_h) rrect(W, H, corner_r);
                translate([wall, wall, floor_t])
                    linear_extrude(shell_h) rrect(W - 2 * wall, H - 2 * wall, corner_r - wall);
            }
            for (p = boss_pos) translate([p[0], p[1], 0]) cylinder(d = boss_d, h = shell_h);
            for (h = mega_holes)
                translate([mega_x0 + h[0], mega_y0 + h[1], 0]) cylinder(d = 6, h = floor_t + mega_standoff_h);
            breadboard_frame();
            module_rails(sd_x0, sd_l, sd_cy, sd_w);
            buzzer_ring();
        }
        for (p = boss_pos) translate([p[0], p[1], floor_t + 3]) cylinder(d = screw_pilot_d, h = shell_h);
        for (h = mega_holes)
            translate([mega_x0 + h[0], mega_y0 + h[1], floor_t + 1]) cylinder(d = 2.6, h = mega_standoff_h + 1);
        wall_cutouts();
        vents();
        keyholes();
    }
}

// ---------------------------------------------------------------- lid (front panel)

tft_holes = [for (sx = [-1, 1], sy = [-1, 1])
    [tft_cx + sx * (tft_l / 2 - tft_hole_inset), tft_cy + sy * (tft_w / 2 - tft_hole_inset)]];

module lid_lip() {
    lw = W - 2 * (wall + fit);
    lh = H - 2 * (wall + fit);
    difference() {
        translate([wall + fit, wall + fit, shell_h - 4]) linear_extrude(4) difference() {
            rrect(lw, lh, corner_r - wall);
            translate([1.6, 1.6]) rrect(lw - 3.2, lh - 3.2, corner_r - wall - 1.6);
        }
        for (p = boss_pos) translate([p[0], p[1], shell_h - 5]) cylinder(d = boss_d + 1.5, h = 6);
    }
}

// Solid block behind the panel: the upright well runs through it, and the AS608 sits in a
// socket at its back end, so the glass is seen at the bottom of a recessed pocket.
fp_z0 = shell_h - fp_well - 5;   // bottom of the 5 mm socket that holds the body

module fp_corral() {
    difference() {
        rect_prism(fp_cx, fp_cy, fp_w + 2 * fit + 3.2, fp_l + 2 * fit + 3.2, fp_z0, shell_h - fp_z0 + 0.1);
        rect_prism(fp_cx, fp_cy, fp_w + 2 * fit, fp_l + 2 * fit, fp_z0 - 1, 6);                 // body socket
        rect_prism(fp_cx, fp_cy + fp_l / 2 + 2, 12, 6, fp_z0 - 1, 6);                          // cable gap, top end
    }
}

module engraving() {
    font = "Liberation Sans:style=Bold";
    translate([0, 0, D - 0.6]) linear_extrude(1) {
        translate([W / 2, H - 9])
            text("CAMP OF COFFEE", size = 5.5, font = font, halign = "center", valign = "center");
        translate([rc_cx, rc_cy]) difference() {
            offset(r = 4) square([rc_l - 14, rc_w - 12], center = true);
            offset(r = 2.8) square([rc_l - 14, rc_w - 12], center = true);
        }
        translate([rc_cx, rc_cy])
            text("TAP CARD", size = 5, font = font, halign = "center", valign = "center");
        translate([fp_cx, fp_cy + fp_hole_dy - fp_hole_h / 2 - 7])
            text("PLACE FINGER", size = 4.5, font = font, halign = "center", valign = "center");
    }
}

module lid() {
    difference() {
        union() {
            translate([0, 0, shell_h]) linear_extrude(lid_t) rrect(W, H, corner_r);
            lid_lip();
            for (p = tft_holes)
                translate([p[0], p[1], shell_h - tft_glass_h]) cylinder(d = 5, h = tft_glass_h + 0.1);
            fp_corral();
        }
        chamfered_window(tft_cx + tft_view_dx, tft_cy, tft_view_l + 1, tft_view_w + 1, 1.5);
        for (p = tft_holes)
            translate([p[0], p[1], shell_h - tft_glass_h - 1]) cylinder(d = 2.2, h = tft_glass_h + 1.5);
        rect_prism(rc_cx, rc_cy, rc_l + 2 * fit, rc_w + 2 * fit, shell_h - 1, 1 + lid_t - rc_skin);
        // upright rounded well down to the glass, with a soft outer edge
        translate([fp_cx, fp_cy + fp_hole_dy, shell_h - fp_well - 0.5])
            rounded_slab(fp_hole_w, fp_hole_h, fp_well_r, fp_well + lid_t + 1);
        hull() {
            translate([fp_cx, fp_cy + fp_hole_dy, D - fp_face_chamfer])
                rounded_slab(fp_hole_w, fp_hole_h, fp_well_r, 0.01);
            translate([fp_cx, fp_cy + fp_hole_dy, D])
                rounded_slab(fp_hole_w + 2 * fp_face_chamfer, fp_hole_h + 2 * fp_face_chamfer, fp_well_r + fp_face_chamfer, 0.5);
        }
        for (p = boss_pos) {
            translate([p[0], p[1], shell_h - 5]) cylinder(d = screw_clear_d, h = D);
            translate([p[0], p[1], D - 1.8]) cylinder(h = 1.81, d1 = screw_clear_d, d2 = csk_d);
        }
        engraving();
    }
}

// ---------------------------------------------------------------- helper for the fingerprint opening

module rounded_slab(w, h, r, t) {
    linear_extrude(t) offset(r = r) square([w - 2 * r, h - 2 * r], center = true);
}

// ---------------------------------------------------------------- desk stand

module stand() {
    sx0 = (W - stand_w) / 2;
    difference() {
        hull() {
            translate([sx0, -stand_base_t, -60]) cube([stand_w, stand_base_t, 140]);
            rotate([-tilt, 0, 0]) {
                translate([sx0, 0, -stand_lip_t]) cube([stand_w, stand_back_h, stand_lip_t]);
                translate([sx0, 0, D]) cube([stand_w, stand_front_h, stand_lip_t]);
            }
        }
        rotate([-tilt, 0, 0]) translate([-1, 0, -fit]) cube([W + 2, H + 50, D + 2 * fit]);
    }
}

// ---------------------------------------------------------------- placeholders (assembly view)

module modules_ghost() {
    color("teal", 0.8) translate([mega_x0, mega_y0, mega_pcb_top - 1.6]) cube([mega_l, mega_w, 1.6]);
    color("silver") translate([mega_x0 - 6.35, mega_y0 + 38.1 - 6, mega_pcb_top]) cube([16.3, 12, 11]);
    color("white", 0.9) rect_prism(bb_cx, bb_cy, bb_l, bb_w, floor_t, bb_h);
    color("black", 0.9) rect_prism(bb_cx + 50, bb_cy, 52, 28.5, floor_t + bb_h + 8, 1.6);
    color("blue", 0.8) translate([sd_x0, sd_cy - sd_w / 2, floor_t]) cube([sd_l, sd_w, 1.6]);
    color("black") translate([bz_cx, H - wall - 15, bz_cz]) rotate([-90, 0, 0]) cylinder(d = bz_d, h = 15);
    color("red", 0.8)
        translate([tft_cx - tft_l / 2, tft_cy - tft_w / 2, shell_h - tft_glass_h - 1.6]) cube([tft_l, tft_w, 1.6]);
    color("black")
        translate([tft_cx + tft_view_dx - 46, tft_cy - 30.5, shell_h - tft_glass_h]) cube([92, 61, tft_glass_h]);
    color("royalblue", 0.8)
        translate([rc_cx - rc_l / 2, rc_cy - rc_w / 2, shell_h + lid_t - rc_skin - 1.6]) cube([rc_l, rc_w, 1.6]);
    color("dimgray") {
        rect_prism(fp_cx, fp_cy, fp_w, fp_l, shell_h - fp_well - fp_body_h, fp_body_h);
    }
}

// ---------------------------------------------------------------- output

if (part == "assembly") {
    rotate([-tilt, 0, 0]) {
        color("BurlyWood") shell();
        color("SaddleBrown") lid();
        if (show_modules) modules_ghost();
    }
    color("DimGray") stand();
} else if (part == "shell") {
    shell();                                          // open side up, no supports
} else if (part == "lid") {
    translate([0, H, D]) rotate([180, 0, 0]) lid();   // face down on the bed
} else if (part == "stand") {
    translate([0, 0, stand_base_t]) rotate([90, 0, 0]) stand();
}
