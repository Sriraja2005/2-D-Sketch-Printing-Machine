"""
AI-Based Sketch Drawing Machine (FINAL COMPLETE VERSION)
"""

import cv2
import numpy as np
import serial
import serial.tools.list_ports
import time
import tkinter as tk
from tkinter import filedialog, messagebox
from PIL import Image, ImageTk

# ───────────────────────────────
# CONFIG
# ───────────────────────────────
CONFIG = {
    "PAPER_WIDTH_MM": 80,     # adjust to your plotter
    "PAPER_HEIGHT_MM": 80,
    "FEED_RATE_DRAW": 1500,
    "PEN_DOWN_S": 30,
    "PEN_UP_S": 90,
    "PEN_DELAY": 0.1,
    "BLUR_KERNEL": 5,
    "CANNY_LOW": 50,
    "CANNY_HIGH": 150,
    "MIN_CONTOUR_AREA": 120,
    "EPSILON": 0.01
}

# ───────────────────────────────
# CAMERA
# ───────────────────────────────
class Camera:
    def __init__(self):
        self.cap = cv2.VideoCapture(0, cv2.CAP_DSHOW)
    def read(self):
        ret, frame = self.cap.read()
        return frame if ret else None

# ───────────────────────────────
# SKETCH PROCESSING
# ───────────────────────────────
class SketchProcessor:

    def generate(self, img):
        gray = cv2.cvtColor(img, cv2.COLOR_BGR2GRAY)
        blur = cv2.GaussianBlur(gray, (5,5), 0)

        edges = cv2.Canny(blur,
                          CONFIG["CANNY_LOW"],
                          CONFIG["CANNY_HIGH"])

        edges = cv2.dilate(edges, None, iterations=2)
        edges = cv2.morphologyEx(edges, cv2.MORPH_CLOSE,
                                 np.ones((3,3), np.uint8))

        return edges

    def contours(self, sketch):
        cnts, _ = cv2.findContours(sketch,
                                   cv2.RETR_EXTERNAL,
                                   cv2.CHAIN_APPROX_SIMPLE)

        filtered = []
        for c in cnts:
            if cv2.contourArea(c) > CONFIG["MIN_CONTOUR_AREA"]:
                epsilon = CONFIG["EPSILON"] * cv2.arcLength(c, True)
                approx = cv2.approxPolyDP(c, epsilon, True)
                if len(approx) > 2:
                    filtered.append(approx)

        return filtered

# ───────────────────────────────
# PATH OPTIMIZATION
# ───────────────────────────────
def optimize_paths(contours):
    if not contours:
        return []
    ordered = [contours.pop(0)]
    while contours:
        last = ordered[-1][0][0]
        dists = [np.linalg.norm(c[0][0] - last) for c in contours]
        idx = np.argmin(dists)
        ordered.append(contours.pop(idx))
    return ordered

# ───────────────────────────────
# GCODE
# ───────────────────────────────
class GCode:

    def scale(self, x, y, w, h):
        mx = x / w * CONFIG["PAPER_WIDTH_MM"]
        my = (1 - y/h) * CONFIG["PAPER_HEIGHT_MM"]
        return round(mx,2), round(my,2)

    def generate(self, contours, shape):
        h, w = shape[:2]

        g = ["G21","G90","G28",
             f"M05 S{CONFIG['PEN_UP_S']}"]

        for c in contours:
            pts = c.reshape(-1,2)
            x0,y0 = self.scale(pts[0][0], pts[0][1], w, h)

            g.append(f"G0 X{x0} Y{y0}")
            g.append(f"M03 S{CONFIG['PEN_DOWN_S']}")

            for p in pts:
                x,y = self.scale(p[0], p[1], w, h)
                g.append(f"G1 X{x} Y{y} F{CONFIG['FEED_RATE_DRAW']}")

            g.append(f"M05 S{CONFIG['PEN_UP_S']}")

        g.append("G0 X0 Y0")
        return "\n".join(g)

# ───────────────────────────────
# SERIAL
# ───────────────────────────────
class Plotter:
    def connect(self):
        ports = serial.tools.list_ports.comports()
        if not ports:
            raise Exception("No Arduino found")
        self.ser = serial.Serial(ports[0].device,115200)
        time.sleep(2)

    def send(self, gcode):
        for line in gcode.split("\n"):
            self.ser.write((line+"\n").encode())
            time.sleep(0.01)

# ───────────────────────────────
# GUI
# ───────────────────────────────
class App:
    def __init__(self):
        self.root = tk.Tk()
        self.root.title("Sketch Drawing Machine")

        self.cam = Camera()
        self.processor = SketchProcessor()
        self.gcode = GCode()

        self.frame = None
        self.gcode_data = ""

        self.build()
        self.update_cam()
        self.root.mainloop()

    def build(self):
        self.cam_label = tk.Label(self.root)
        self.cam_label.grid(row=0,column=0)

        self.sketch_label = tk.Label(self.root)
        self.sketch_label.grid(row=0,column=1)

        tk.Button(self.root,text="Capture",
                  command=self.capture).grid(row=1,column=0)

        tk.Button(self.root,text="Load Image",
                  command=self.load).grid(row=1,column=1)

        tk.Button(self.root,text="Send to Plotter",
                  command=self.send).grid(row=2,column=0,columnspan=2)

    def update_cam(self):
        frame = self.cam.read()
        if frame is not None:
            self.frame = frame
            img = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
            img = ImageTk.PhotoImage(Image.fromarray(img).resize((320,240)))
            self.cam_label.config(image=img)
            self.cam_label.image = img

        self.root.after(30, self.update_cam)

    def process(self, img):
        sketch = self.processor.generate(img)

        contours = self.processor.contours(sketch)
        contours = optimize_paths(contours)

        self.gcode_data = self.gcode.generate(contours, img.shape)

    # ✅ Invert ONLY for display (fixes black background issue)
        preview = cv2.bitwise_not(sketch)
        preview = cv2.cvtColor(preview, cv2.COLOR_GRAY2RGB)

        preview = ImageTk.PhotoImage(Image.fromarray(preview).resize((320,240)))

        self.sketch_label.config(image=preview)
        self.sketch_label.image = preview

    def capture(self):
        if self.frame is not None:
            self.process(self.frame)

    def load(self):
        path = filedialog.askopenfilename()
        if path:
            img = cv2.imread(path)
            self.process(img)

    def send(self):
        try:
            p = Plotter()
            p.connect()
            p.send(self.gcode_data)
            messagebox.showinfo("Done","Sent to plotter")
        except Exception as e:
            messagebox.showerror("Error",str(e))

# ───────────────────────────────
# RUN
# ───────────────────────────────
if __name__ == "__main__":
    App()