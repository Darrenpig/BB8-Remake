from setuptools import find_packages, setup

package_name = 'uart_cmd_vel'

setup(
    name=package_name,
    version='0.1.0',
    packages=find_packages(exclude=['test']),
    data_files=[
        ('share/ament_index/resource_index/packages',
            ['resource/' + package_name]),
        ('share/' + package_name, ['package.xml']),
    ],
    install_requires=['setuptools'],
    zip_safe=True,
    maintainer='root',
    maintainer_email='root@rdk.local',
    description='Bridge: subscribe /cmd_vel and send custom protocol frames over UART.',
    license='Apache-2.0',
    tests_require=['pytest'],
    entry_points={
        'console_scripts': [
            'cmd_vel_uart_node = uart_cmd_vel.cmd_vel_uart_node:main',
        ],
    },
)
