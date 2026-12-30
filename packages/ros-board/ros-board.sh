# ros-board: the board itself as a node of ROS 2, with nothing connected to it.   ros-board [AGENT[:PORT]]
#   /pico/temperature  Float32   the chip, in degrees Celsius      /pico/memory  Int32   free, in KB       once a second
#   /pico/led          Bool      1 and 0 switch the light          ros2 topic pub --once /pico/led std_msgs/msg/Bool "{data: true}"
# On the computer:  docker run -it --rm --net=host microros/micro-ros-agent:jazzy tcp4 --port 8888
[ -n "$1" ] && echo "$1" > /etc/ros
if [ ! -s /etc/ros ]; then
	echo "The computer with the micro-ROS agent, which was started there with: tcp4 --port 8888"
	printf 'Its address, for example 192.168.1.20:8888: '; read -r a; [ -n "$a" ] || exit 1; echo "$a" > /etc/ros
fi
echo "Agent: $(head -1 /etc/ros)   (another one: ros-board ADDRESS)   Ctrl-C ends it"
values() { while sleep 1; do echo "/pico/temperature $(temp -n)"; echo "/pico/memory $(free | awk '/^Mem/ { print $7 }')"; done; }
values | ros -n pico pub /pico/temperature Float32 pub /pico/memory Int32 sub /pico/led Bool | while read -r topic on; do
	[ "$on" ] || on=$topic
	case $on in 1) led on; echo "light on";; 0) led off; echo "light off";; esac
done
