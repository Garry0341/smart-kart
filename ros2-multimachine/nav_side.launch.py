#!/usr/bin/env python3
"""【J3455·运行侧】卡丁车运行拆分版——只跑感知定位与导航决策（不跑仿真）。

与本机仿真侧(sim_side.launch.py)通过 ROS 2 DDS 跨机协作：
  J3455:  robot_state_publisher + SLAM Toolbox + Nav2 + RViz(可选)
  本机:   gz sim + 控制器 + /scan + /odom + /tf + /clock

用法（J3455 原生 Ubuntu 24.04 + Docker，容器 --network host 启动）：
  source /opt/ros/jazzy/setup.bash; source /root/kart_ws/install/setup.bash
  ros2 launch kart_bringup nav_side.launch.py

跨机通信：见 多机部署说明.md。
"""
from launch import LaunchDescription
from launch.actions import IncludeLaunchDescription, TimerAction, ExecuteProcess
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch_ros.actions import Node
from ament_index_python.packages import get_package_share_directory
import os
import xacro


def generate_launch_description():
    bringup = get_package_share_directory('kart_bringup')
    desc_pkg = get_package_share_directory('kart_description')
    nav2_bringup = get_package_share_directory('nav2_bringup')
    slam_toolbox = get_package_share_directory('slam_toolbox')

    nav2_params = os.path.join(bringup, 'config', 'nav2_params.yaml')
    slam_params = os.path.join(bringup, 'config', 'slam_params.yaml')
    rviz_config = os.path.join(bringup, 'rviz', 'kart_nav.rviz')
    xacro_path = os.path.join(desc_pkg, 'urdf', 'kart.xacro')

    # 1) robot_state_publisher：发布 URDF 静态 TF（base_link->lidar_link 等，SLAM 依赖）
    robot_desc = xacro.process_file(xacro_path).toprettyxml()
    rsp = Node(
        package='robot_state_publisher',
        executable='robot_state_publisher',
        name='robot_state_publisher',
        parameters=[{'robot_description': robot_desc, 'use_sim_time': True}],
        output='screen')

    # 2) SLAM Toolbox 建图（订阅本机 /scan /tf）
    slam = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            os.path.join(slam_toolbox, 'launch', 'online_async_launch.py')),
        launch_arguments={'slam_params_file': slam_params,
                          'use_sim_time': 'true'}.items())

    # 3) Nav2 导航栈（最小集合）
    nav2 = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            os.path.join(bringup, 'launch', 'navigation_minimal.launch.py')),
        launch_arguments={'use_sim_time': 'true'}.items())

    # 4) RViz 可视化（可选；原生 Linux 直连显示器）
    rviz = ExecuteProcess(
        cmd=['bash', '-c',
             'QT_QPA_PLATFORM=xcb rviz2 -d ' + rviz_config],
        output='screen')

    return LaunchDescription([
        rsp,
        TimerAction(period=12.0, actions=[slam]),
        TimerAction(period=14.0, actions=[nav2]),
        TimerAction(period=16.0, actions=[rviz]),
    ])
