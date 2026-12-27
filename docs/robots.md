# Robots

    pkg install rover              # brings robot-parts with it

**Nothing here has seen a real motor, encoder or servo yet.** The arithmetic was compared with python3 (`test/robot-parts.py`), the pulses, the encoders and the stopping were tried on the simulated board with two simulated motors at its pins (`test/rover.sh`). Put the wheels in the air the first time.

## Parts for programs in PicoLyne
The package [`robot-parts`](../packages/robot-parts) puts these into `/usr/local/share/lyne`; `import NAME` finds them there. Each file says at its top how it is used.

| | |
|---|---|
| `motor` | up to three DC motors on a TB6612, L298N or DRV8833: -100 to 100 %, `brake`, `coast` |
| `encoder` | up to four quadrature encoders, every edge counted |
| `pid` | a controller with a fixed step, limits, and a sum that waits while the output is at its limit |
| `diffdrive` | two wheels: their speeds from ahead and turning; x, y and heading from the counts |
| `pca9685` | 16 servos over I2C |

One motor that keeps its speed:

    import motor, encoder, pid
    m = motor.start(7, 8, 6)               # IN1, IN2, PWM
    e = encoder.start(12)                  # A on 12, B on 13
    c = pid.Pid(0.05, 0.4)
    last = 0
    every 20 ms:
        n = encoder.count(e)
        speed = (n - last) * 50            # counts in a second
        last = n
        motor.set(m, pid.step(c, 800, speed), 100)

**Motors that stop by themselves.** The third number of `motor.set` is a time in milliseconds. The PIO counts the pulses, not the program: when no new command comes, they end, also when the program was killed, hangs, or Linux does. With 20 kHz that can be 204 ms at most. Without the third number the motor goes on, even after the end of the program.

**Encoders** are read by the second PIO in ten of its steps, 67 ns at 150 MHz. On the simulated board 11 241 steps with 800 ns between them came back without one missing; a motor with 1320 counts for a turn makes 4400 a second at 200 turns a minute. There is no filter: long cables next to a motor's may need one.

The first PIO also makes the light of `pixels()`, both work together. The third one belongs to the radio. I2C is on pins 4 and 5.

A driver for the distance sensor VL53L0X is not here: its datasheet does not say which registers start it.

## rover
A base with two driven wheels and a caster. Copy `/usr/local/share/rover/rover.txt` to `/data/rover.txt`, write down pins and sizes and start `rover &`.

**From a telephone:** `http://pico.local:7300`. A stick to pull, the speed, the way driven so far, and a red button. (`wifi own` makes the board its own network when there is none.)

<img src="rover.png" width="300" alt="The page of rover while a simulated base drives">

**From a program or by hand:**

    $ nc pico.local 7300
                                   an empty line is enough to listen
    0.1 0.5                        ahead in m/s, turning in radians a second
    0.012 0.001 0.043 0.098 0.487  comes back ten times a second: x y heading v w
    stop

**From ROS 2,** with the package [`ros`](../packages/ros) and a computer that runs the micro-ROS agent:

    mkfifo /tmp/odom
    ros pub /odom Odometry sub /cmd_vel Twist < /tmp/odom | rover --ros > /tmp/odom &

`rover --pipe` does the same without the names of the topics, for anything else that writes and reads lines.

A command holds for half a second, then the rover brakes, so whoever drives has to repeat it; the page does so ten times a second while the stick is held, and says `stop` when it is let go. It also brakes when the one who drove hangs up. When the program ends or is killed, even with `kill -9`, the pulses end after a tenth of a second. There is no password: everybody on the network can drive it. Pages from elsewhere in the same browser cannot.
