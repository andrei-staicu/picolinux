#!/usr/bin/env python3
"""The other end for test/ros.sh: reads and writes topics as ROS 2 does, over plain DDS, with the names and types of ROS messages.
  ros-peer.py hear TOPIC TYPE COUNT SECONDS     prints what comes          needs: pip install cyclonedds
  ros-peer.py say TOPIC TYPE COUNT VALUES..     sends the same COUNT times, ten a second"""
import os, sys, time, types
# finds the agent on this computer also where the network has no multicast
os.environ.setdefault('CYCLONEDDS_URI', '<CycloneDDS><Domain><Discovery><ParticipantIndex>auto</ParticipantIndex><Peers><Peer address="127.0.0.1"/></Peers></Discovery></Domain></CycloneDDS>')
from dataclasses import dataclass
from cyclonedds.domain import DomainParticipant
from cyclonedds.idl import IdlStruct
from cyclonedds.idl.types import array, float32, float64, int32, uint32
from cyclonedds.core import Qos, Policy
from cyclonedds.pub import DataWriter
from cyclonedds.sub import DataReader
from cyclonedds.topic import Topic
from cyclonedds.util import duration
def make(pkg, name, **f): t = types.new_class(name, (IdlStruct,), {'typename': f'{pkg}::msg::dds_::{name}_'}, lambda n: n.update(__annotations__=f, __module__=__name__)); globals()[name] = dataclass(t)
make('std_msgs', 'String', data=str); make('std_msgs', 'Float32', data=float32); make('std_msgs', 'Float64', data=float64); make('std_msgs', 'Int32', data=int32); make('std_msgs', 'Bool', data=bool)
make('builtin_interfaces', 'Time', sec=int32, nanosec=uint32); make('std_msgs', 'Header', stamp=Time, frame_id=str)
make('geometry_msgs', 'Vector3', x=float64, y=float64, z=float64); make('geometry_msgs', 'Point', x=float64, y=float64, z=float64); make('geometry_msgs', 'Quaternion', x=float64, y=float64, z=float64, w=float64)
make('geometry_msgs', 'Twist', linear=Vector3, angular=Vector3); make('geometry_msgs', 'Pose', position=Point, orientation=Quaternion)
make('geometry_msgs', 'PoseWithCovariance', pose=Pose, covariance=array[float64, 36]); make('geometry_msgs', 'TwistWithCovariance', twist=Twist, covariance=array[float64, 36])
make('nav_msgs', 'Odometry', header=Header, child_frame_id=str, pose=PoseWithCovariance, twist=TwistWithCovariance)
make('sensor_msgs', 'Imu', header=Header, orientation=Quaternion, orientation_covariance=array[float64, 9], angular_velocity=Vector3, angular_velocity_covariance=array[float64, 9], linear_acceleration=Vector3, linear_acceleration_covariance=array[float64, 9])
make('sensor_msgs', 'Temperature', header=Header, temperature=float64, variance=float64)
def main():
    what, topic, kind, count = sys.argv[1], 'rt' + sys.argv[2], globals()[sys.argv[3]], int(sys.argv[4])
    p = DomainParticipant(0); q = Qos(Policy.Reliability.Reliable(duration(seconds=1)), Policy.History.KeepLast(10)); t = Topic(p, topic, kind)
    if what == 'hear':
        r = DataReader(p, t, qos=q); n = 0; end = time.time() + float(sys.argv[5])
        while n < count and time.time() < end:
            for m in r.take(10): print(m, flush=True); n += 1
            time.sleep(.02)
        return n < count
    w = DataWriter(p, t, qos=q); v = sys.argv[5:]; time.sleep(3)
    f = lambda i: float(v[i])
    m = kind(Vector3(f(0), 0., 0.), Vector3(0., 0., f(1))) if kind is Twist else kind(v[0]) if kind is String else kind(int(v[0])) if kind is Int32 else kind(v[0] == '1') if kind is Bool else kind(f(0))
    for i in range(count): w.write(m); time.sleep(.1)
    time.sleep(.5)
sys.exit(main())
