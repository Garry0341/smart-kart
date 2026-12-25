#!/usr/bin/env python3
"""【本机·仿真侧】卡丁车仿真拆分版——只跑仿真与底盘执行（不跑 SLAM/Nav2）。

与 J3455 运行侧(nav_side.launch.py)通过 ROS 2 DDS 跨机协作：
  本机:   gz sim + 控制器 + 合成激光 + 时钟 + 里程中继 + 指令桥
  J3455:  robot_state_publisher + SLAM + Nav2 + RViz(可选)

用法（本机容器内）：
  source /opt/ros/jazzy/setup.bash; source /root/kart_ws/install/setup.bash
  ros2 launch kart_bringup sim_side.launch.py

跨机通信：见 多机部署说明.md（Discovery Server 或 --network host）。
"""
from launch import LaunchDescription
from launch.actions import IncludeLaunchDescription, TimerAction
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch_ros.actions import Node
from ament_index_python.packages import get_package_share_directory
import os


def generate_launch_description():
    desc_pkg = get_package_share_directory('kart_description')
    ctrl_pkg = get_package_share_directory('kart_control')
    xacro_path = os.path.join(desc_pkg, 'urdf', 'kart.xacro')
    world_path = os.path.join(desc_pkg, 'world', 'kart_loop.sdf')
    gz_sim_pkg = get_package_share_directory('ros_gz_sim')
    bridge_config = os.path.join(
        get_package_share_directory('kart_bringup'), 'config', 'bridge_config.yaml')

    # 1) Gazebo Harmonic（headless 服务端，-s 仅服务端无 GUI）
    gz_sim = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            os.path.join(gz_sim_pkg, 'launch', 'gz_sim.launch.py')),
        launch_arguments={'gz_args': world_path + ' -s -r'}.items())

    # 2) 车实体生成进 Gazebo
    spawn = Node(
        package='ros_gz_sim',
        executable='create',
        arguments=['-world', 'kart_loop',
                   '-topic', '/robot_description',
                   '-name', 'kart', '-z', '0.1'],
        output='screen')

    # 3) 控制器（连 Gazebo，必须在仿真侧）
    jsp = Node(package='controller_manager', executable='spawner',
               arguments=['joint_state_broadcaster',
                          '--controller-manager', '/controller_manager'], output='screen')
    ack = Node(package='controller_manager', executable='spawner',
               arguments=['ackermann_steering_controller',
                          '--controller-manager', '/controller_manager'], output='screen')

    # 4) 仿真时钟桥：/world/kart_loop/clock(gz) -> /clock(ros)
    clock_bridge = Node(package='ros_gz_bridge', executable='bridge_node',
                        name='clock_bridge',
                        parameters=[{'config_file': bridge_config}], output='screen')

    # 5) 合成激光雷达 -> /scan（运行侧 SLAM 订阅）
    lidar_sim = Node(package='kart_control', executable='kart_lidar_sim.py',
                     name='kart_lidar_sim',
                     parameters=[{'use_sim_time': True}], output='screen')

    # 6) 里程/里程 TF 中继 -> /odom + /tf（运行侧 SLAM/Nav2 订阅）
    odom_relay = Node(package='kart_control', executable='odom_relay.py',
                      name='odom_relay', output='screen')

    # 7) Nav2 的 /cmd_vel -> 控制器 /ackermann_steering_controller/reference
    cmd_bridge = Node(package='kart_control', executable='cmd_vel_to_reference.py',
                      name='cmd_vel_to_reference',
                      parameters=[{'use_sim_time': True}], output='screen')

    return LaunchDescription([
        gz_sim,
        TimerAction(period=5.0, actions=[spawn]),
        TimerAction(period=9.0, actions=[jsp]),
        TimerAction(period=9.0, actions=[ack]),
        clock_bridge,
        lidar_sim,
        odom_relay,
        cmd_bridge,
    ])
