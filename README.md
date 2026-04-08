# AI-Based Real-Time Image to Sketch Drawing Machine

A complete end-to-end system: webcam → edge detection → vector paths → G-code → physical plotter drawing.

---

## Table of Contents
1. [System Overview](#system-overview)
2. [Hardware Parts List](#hardware-parts-list)
3. [Circuit Diagram](#circuit-diagram)
4. [Wiring Connections](#wiring-connections)
5. [Software Installation](#software-installation)
6. [Step-by-Step Execution Guide](#step-by-step-execution-guide)
7. [Calibrating Your Plotter](#calibrating-your-plotter)
8. [Tuning for Better Drawings](#tuning-for-better-drawings)
9. [Troubleshooting](#troubleshooting)
10. [How the Pipeline Works](#how-the-pipeline-works)

---

## System Overview

```
Webcam
  │
  ▼
[Python: OpenCV]
  │  Gaussian Blur → Canny Edges → Morphological Cleanup
  ▼
[Edge Image]
  │
  ▼
[Contour Extraction]
  │  Filter noise → Douglas-Peucker simplify → Nearest-neighbour sort
  ▼
[G-code Generator]
  │  G0/G1 moves + M03/M05 pen control
  ▼
[Serial → Arduino]
  │  Line-by-line GRBL streaming
  ▼
[CNC Shield + Steppers + Servo]
  │
  ▼
Paper Drawing ✏️
```

---

## Hardware Parts List

| Component | Quantity | Notes |
|---|---|---|
| Arduino UNO R3 | 1 | Nano/Mega also works |
| CNC Shield v3.0 | 1 | Plugs onto UNO headers |
| A4988 Stepper Driver | 2 | X-axis + Y-axis; DRV8825 is better |
| NEMA 17 Stepper Motor | 2 | 1.8°, 200 steps/rev |
| SG90 Servo Motor | 1 | Pen lift mechanism |
| GT2 Timing Belt | 2m | 2mm pitch |
| GT2 Pulley (20 tooth) | 2 | For NEMA17 shaft |
| Linear Rail + Carriage | 2 | MGN12 or V-slot 2020 |
| Lead Screw 8mm OR Belt | — | For Y-axis drive |
| 12V 5A Power Supply | 1 | For stepper motors |
| USB-A to USB-B cable | 1 | Arduino ↔ PC |
| Webcam (720p or better) | 1 | Any USB webcam |
| Pen holder | 1 | 3D-print or DIY |

**Estimated cost:** $40–80 (budget build with V-slot frame)

---

## Circuit Diagram

```
                       12V DC PSU
                      +──────────+
                      │  + │  − │
                      └──┬──┬───┘
                         │  │
          ┌──────────────┘  └──────────────┐
          │  VIN                        GND │
          │                                 │
     ┌────┴────────────────────────────────┴────┐
     │           CNC Shield v3.0                │
     │  ┌──────────┐  ┌──────────┐              │
     │  │ A4988 X  │  │ A4988 Y  │              │
     │  │ STEP=D2  │  │ STEP=D3  │              │
     │  │ DIR =D5  │  │ DIR =D6  │              │
     │  │ EN  =D8  │  │ EN  =D8  │              │
     │  └────┬─────┘  └────┬─────┘              │
     │       │              │                    │
     └───────┼──────────────┼────────────────────┘
             │              │
     ┌───────┴─┐     ┌──────┴──┐
     │ NEMA17  │     │ NEMA17  │
     │ X-Motor │     │ Y-Motor │
     └─────────┘     └─────────┘

     Servo SG90:
       Red   → 5V  (Arduino 5V pin)
       Brown → GND (Arduino GND)
       Orange→ D11 (PWM signal)

     Webcam → USB port of PC/Laptop

     Arduino → USB to PC (for serial G-code)
```

### Microstepping Jumpers on CNC Shield

Place jumpers under each driver module:

| M0 | M1 | M2 | Steps |
|----|----|-----|-------|
| — | — | — | Full (1) |
| ✓ | — | — | Half (2) |
| — | ✓ | — | 1/4 |
| ✓ | ✓ | — | 1/8 |
| ✓ | ✓ | ✓ | **1/16 ← recommended** |

---

## Wiring Connections

### A4988 Driver to NEMA17 Motor

```
A4988 Pin   → NEMA17 Coil
  1A        → Coil A+ (Black)
  1B        → Coil A- (Green)
  2A        → Coil B+ (Red)
  2B        → Coil B- (Blue)
```

If your motor spins the wrong direction: swap 1A↔1B **or** 2A↔2B.

### A4988 Current Limit (IMPORTANT)

Before powering up, set Vref on each A4988:
- `Vref = (Motor current × 8 × Rsense) / 5`
- Typical NEMA17 (1.5A) with Rsense=0.1Ω: `Vref = 0.24V`
- Measure between VREF pot and GND with motor connected but not moving.

### Servo to Arduino

```
Arduino Pin D11 (PWM) ─── Orange wire of SG90
Arduino 5V            ─── Red wire of SG90
Arduino GND           ─── Brown/Black wire of SG90
```

---

## Software Installation

### Step 1: Install Python dependencies

```bash
# Clone or download the project
cd sketch_machine/

# Create virtual environment (recommended)
python -m venv venv
source venv/bin/activate     # Linux/Mac
venv\Scripts\activate        # Windows

# Install packages
pip install -r requirements.txt
```

### Step 2: Install Arduino IDE

Download from https://www.arduino.cc/en/software

### Step 3: Upload Arduino firmware

1. Open `arduino/sketch_machine.ino` in Arduino IDE
2. Select **Tools → Board → Arduino UNO**
3. Select **Tools → Port → COMx** (your Arduino port)
4. Click **Upload** (Ctrl+U)
5. Open Serial Monitor at 115200 baud — you should see: `ok`

### Step 4: Optional — Download HED model

For better edge detection on faces/complex images:
```bash
mkdir models/
# Download from (each ~56MB):
# https://github.com/s9xie/hed/tree/master/examples/hed
# Place deploy.prototxt and hed_pretrained_bsds.caffemodel in models/
```

---

## Step-by-Step Execution Guide

### GUI Mode (recommended for beginners)

```bash
python main.py
```

**Step-by-step:**
1. The webcam preview opens automatically
2. Point camera at your subject (face, object, or drawing)
3. Adjust **Canny Low / High** sliders until the sketch looks clean
4. Adjust **Detail Level** slider — lower = more detail, higher = smoother lines
5. Click **📸 Capture** to freeze and process the frame
6. Review the sketch preview on the right
7. Click **💾 Save G-code** to export `output.gcode`
8. Place paper on the plotter, load pen, home the machine
9. Click **🖨️ Send to Plotter** to start drawing

### CLI Mode (no display / Raspberry Pi)

```bash
python main.py cli
```

Press **SPACE** in the webcam window to capture. The script saves `output.gcode` and `sketch_preview.png`, then optionally sends to the plotter.

### Manual G-code Testing

```bash
# Install a G-code sender like bCNC or UGS
# Or use the built-in serial tester:
python -c "
import serial, time
s = serial.Serial('COM3', 115200)  # adjust port
time.sleep(2)
for cmd in ['G21','G90','G28 X0 Y0','G0 X10 Y10','G0 X0 Y0']:
    s.write((cmd+'\n').encode())
    print(s.readline())
"
```

---

## Calibrating Your Plotter

### Steps per mm

Open `arduino/sketch_machine.ino` and find:
```c
#define STEPS_PER_MM_X  80.0f
#define STEPS_PER_MM_Y  80.0f
```

Calculate yours:
```
steps_per_mm = (motor_steps × microstepping) / mm_per_revolution
```

Example with GT2 belt + 20T pulley:
```
mm_per_rev  = 20 × 2mm = 40mm
steps_per_mm = (200 × 16) / 40 = 80  ← default is correct
```

**Verification test:**
1. Send `G0 X100 Y0` and measure actual travel
2. If it moved 95mm: `new_steps_mm = 80 × (100/95) = 84.2`
3. Update the define and re-upload

### Servo Angles

Adjust pen up/down positions in `arduino/sketch_machine.ino`:
```c
#define SERVO_PEN_UP    90   // increase if pen still touches paper
#define SERVO_PEN_DOWN  30   // decrease if pen doesn't reach paper
```

And mirror in Python's `CONFIG` dict in `main.py`:
```python
"PEN_DOWN_S": 30,
"PEN_UP_S":   90,
```

### Paper Size

Set drawing area to match your actual plotter travel:
```python
"PAPER_WIDTH_MM":  200,   # max X travel
"PAPER_HEIGHT_MM": 150,   # max Y travel
```

---

## Tuning for Better Drawings

### Parameter Guide

| Parameter | Effect | Increase if… | Decrease if… |
|---|---|---|---|
| `CANNY_LOW` | Edge sensitivity | Missing edges | Too much noise |
| `CANNY_HIGH` | Strong edge threshold | Broken lines | Double/ghost lines |
| `BLUR_KERNEL` | Noise removal | Grainy output | Losing fine detail |
| `DP_EPSILON` | Path simplification | Jagged/sharp corners | Too many steps |
| `MIN_CONTOUR_AREA` | Noise filter | Stray marks on paper | Missing small detail |

### Lighting Tips

- Even, diffuse lighting gives the cleanest edges
- Avoid harsh shadows across the face/subject
- Side lighting creates dramatic edges (good for faces)
- Backlighting creates silhouettes (good for simple shapes)

### Subject-Specific Settings

**Faces:**
```python
"CANNY_LOW":  30,
"CANNY_HIGH": 100,
"BLUR_KERNEL": 7,
"DP_EPSILON": 2.0,
```

**Objects / Buildings:**
```python
"CANNY_LOW":  50,
"CANNY_HIGH": 150,
"BLUR_KERNEL": 5,
"DP_EPSILON": 1.0,
```

**Hands:**
```python
"CANNY_LOW":  40,
"CANNY_HIGH": 120,
"BLUR_KERNEL": 5,
"DP_EPSILON": 1.5,
```

---

## Troubleshooting

| Problem | Cause | Fix |
|---|---|---|
| Motors don't move | Drivers not enabled or wiring | Check ENABLE pin LOW, re-check coil wiring |
| Motors skip steps | Current too low or speed too high | Increase Vref, reduce FEED_RATE |
| Wrong scale on paper | Steps/mm wrong | Measure and recalculate STEPS_PER_MM |
| Pen drags when moving | Servo angle wrong | Increase SERVO_PEN_UP angle |
| Pen doesn't touch | Servo angle wrong | Decrease SERVO_PEN_DOWN angle |
| Serial "no port found" | Arduino not connected | Check USB, try different port in CONFIG |
| Sketch too noisy | CANNY_LOW too low | Increase CANNY_LOW to 60–80 |
| Missing contours | CANNY_HIGH too high | Decrease CANNY_HIGH to 100–120 |
| Machine goes out of bounds | Paper size mismatch | Reduce PAPER_WIDTH/HEIGHT in CONFIG |

---

## How the Pipeline Works

### 1. Edge Detection (Canny)
```
Original Image
     ↓
Gaussian Blur (remove sensor noise)
     ↓
Sobel gradient in X and Y
     ↓
Non-maximum suppression (thin edges to 1px)
     ↓
Double threshold (low = weak, high = strong edges)
     ↓
Edge tracking: keep weak edges connected to strong ones
     ↓
Binary Edge Map
```

### 2. Morphological Cleanup
- **Close** (dilate then erode): fills tiny gaps in edge lines → more continuous strokes
- **Open** (erode then dilate): removes isolated single pixels → cleaner image

### 3. Contour → G-code Mapping
Each contour is a list of (x, y) pixel coordinates. These are scaled to mm:
```
x_mm = (x_pixel / image_width) × paper_width_mm
y_mm = (1 - y_pixel / image_height) × paper_height_mm
```
Y is flipped because image Y=0 is at the top, machine Y=0 is at the bottom.

### 4. Path Optimization
Nearest-neighbour algorithm: always draw the closest undrawn path next.
This reduces total pen-up travel by 40–70% compared to random order.

### 5. GRBL Protocol
Python sends one G-code line, waits for Arduino to respond `ok`, then sends the next. This prevents buffer overflow and ensures no commands are lost.
