import math
import socket
import threading
import tkinter as tk
import struct
import queue

s:socket.socket = None

log_queue = queue.Queue()

is_braking = False
is_halted = False
is_swinging = False

def tcp_handler():
    global s, angle, velo, is_halted, is_braking, is_swinging
    host = 'esp.local'
    port = 3333

    write_log(f"Connecting to {host}:{port}")

    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        s.connect((host, port))
        write_log("Connected", "success")
        while True:
            buf = s.recv(1024)
            if not buf:
                break
            if buf[0] == 0x01:
                while len(buf) < 10:
                    buf += s.recv(10 - len(buf))
                bit_mask = buf[1]
                is_braking = bit_mask & 1
                is_halted = bit_mask & 2
                is_swinging = bit_mask & 4
                angle, velo = struct.unpack('!ff', buf[2:10])


                #print(f"angle={angle:.3f}, vel={velo:.3f}")
            else:
                print(buf[0])
                write_log("MSG: " + str(buf))
    except Exception as e:
        write_log(f"Error: {e}", "error")
    s = None

def connect():
    if s:
        write_log("Can't connect: already connected/connecting", "warn")
        return
    threading.Thread(target=tcp_handler, daemon=True).start()

brake_enabled = False
def toggle_reaction_brake():
    global s
    if not s:
        return

    write_log("Toggle Reaction Brake")

    s.sendall(b"\x01")

def toggle_halt():
    global s
    if not s:
        return
    write_log("Toggle Halt")
    s.sendall(b"\x04")

def update_pd():
    global s
    if not s:
        return

    write_log("Sending PD update")

    p = float(p_entry.get())
    d = float(d_entry.get())
    swing_fac = float(swing_fac_entry.get())
    swing_zone = float(swing_zone_entry.get())
    hold_zone = float(hold_zone_entry.get())
    dead_band = float(dead_band_entry.get())
    base_current = float(base_current_entry.get())
    desat = float(desat_entry.get())
    packet = (
            b'\x02' +
            struct.pack('!f', p) +
            struct.pack('!f', d) +
            struct.pack('!f', swing_fac) +
            struct.pack('!f', swing_zone) +
            struct.pack('!f', hold_zone) +
            struct.pack('!f', dead_band) +
            struct.pack('!f', base_current) +
            struct.pack('!f', desat)
    )
    s.sendall(packet)

def kick():
    global s
    if not s:
        return
    write_log("Sending Kick")
    s.sendall(b"\x03")

root = tk.Tk()
print(root.tk.call("info", "patchlevel"))
root.title("Pendulum Control")

left = tk.Frame(root)
left.grid(row=0, column=0)

canvas = tk.Canvas(root, width=600, height=450, bg="white")
canvas.grid(row=0, column=1)

angle:float = 0.0
velo:float = 0.2

pivot_x = 300
pivot_y = 225
length = 150


canvas.create_line(pivot_x, 0, pivot_x, 450, width=1, fill="gray")
canvas.create_line(0, pivot_y, 600, pivot_y, width=1, fill="gray")

rod = canvas.create_line(0, 0, 0, 0, width=3, fill="black")
bob = canvas.create_oval(0, 0, 0, 0, fill="red")
vel_arrow = canvas.create_line(
    0, 0, 0, 0,
    fill="green",
    width=3,
    arrow=tk.LAST
)


tk.Button(left, text="Connect", command=connect).pack()
motor_button = tk.Button(left, text="Toggle Motor Power", command=toggle_halt)
motor_button.pack()

tk.Label(left, text="P, D, swing factor").pack()
p_entry = tk.Entry(left, bg="black")
p_entry.insert(0, "20")
p_entry.pack()

d_entry = tk.Entry(left, bg="black")
d_entry.insert(0, "3")
d_entry.pack()

swing_fac_entry = tk.Entry(left, bg="black")
swing_fac_entry.insert(0, "1.2")
swing_fac_entry.pack()

tk.Label(left, text="Swing zone, Hold zone").pack()
swing_zone_entry = tk.Entry(left, bg="black")
swing_zone_entry.insert(0, "0.5")
swing_zone_entry.pack()

hold_zone_entry = tk.Entry(left, bg="black")
hold_zone_entry.insert(0, "0.4")
hold_zone_entry.pack()

tk.Label(left, text="Dead Band, Base Current").pack()
dead_band_entry = tk.Entry(left, bg="black")
dead_band_entry.insert(0, "0.05")
dead_band_entry.pack()

base_current_entry = tk.Entry(left, bg="black")
base_current_entry.insert(0, "0.4")
base_current_entry.pack()

tk.Label(left, text="Desaturation").pack()
desat_entry = tk.Entry(left, bg="black")
desat_entry.insert(0, "0.1")
desat_entry.pack()



tk.Button(left, text="Update Controller", command=update_pd).pack()


brake_btn = tk.Button(left, text="Toggle Reaction Brake", command=toggle_reaction_brake, background="red")
brake_btn.pack()

tk.Button(left, text="Kick", command=kick).pack()


frame = tk.Frame(root, bg="black")
frame.grid(row=1, column=0, sticky="nsew", columnspan=2)

scrollbar = tk.Scrollbar(frame)
scrollbar.pack(side="right", fill="y")

log = tk.Text(
    frame,
    wrap="word",
    yscrollcommand=scrollbar.set,
    state="disabled",
    bg="black",
)
log.pack(side="left", fill="both", expand=True)

scrollbar.config(command=log.yview)

log.tag_config("info", foreground="white")
log.tag_config("success", foreground="green")
log.tag_config("error", foreground="red")
log.tag_config("warn", foreground="orange")

root.columnconfigure(1, weight=2)  # Column 0 expands
root.columnconfigure(0, weight=1)  # Column 0 expands
root.rowconfigure(0, weight=2)     # Row 0 expands
root.rowconfigure(1, weight=1)



def process_log_queue():
    while not log_queue.empty():
        msg, tag = log_queue.get()
        log.config(state="normal")          # temporarily enable editing
        log.insert("end", msg + "\n", tag)       # append text
        log.config(state="disabled")        # lock again
    log.see("end")                      # auto-scroll to bottom

    root.after(50, process_log_queue)


def write_log(msg, tag="info"):
    log_queue.put((msg,tag))

def heartbeat():
    print("heartbeat")
    root.after(1000, heartbeat)

def update_pendulum():
    global angle
    theta = -angle # weird pendulum angles
    dt = 32

    x = pivot_x + length * math.sin(theta)
    y = pivot_y + length * math.cos(theta)

    display_vel = (-velo * 180 / math.pi) * 0.2

    canvas.coords(rod, pivot_x, pivot_y, x, y)
    canvas.coords(bob, x - 15, y - 15, x + 15, y + 15)
    canvas.coords(vel_arrow, x, y, x + display_vel * math.cos(angle), y + display_vel * math.sin(angle))
    #canvas.itemconfig(vel_arrow, extent=velo*180/math.pi)

    if is_swinging:
        canvas.itemconfig(bob, fill="blue")
    else:
        canvas.itemconfig(bob, fill="green")

    #angle = angle + velo * (1000/dt)

    if is_halted:
        motor_button.config(text="Enable Motor Power")
    else:
        motor_button.config(text="Disable Motor Power")

    if is_braking:
        brake_btn.config(text="Disable Braking")
    else:
        brake_btn.config(text="Enable Braking")

    root.after(dt, update_pendulum)

update_pendulum()

#heartbeat()

process_log_queue()
root.mainloop()