How to configure your MattzoController
**************************************
The controller uses three configuration files:

1. controller_config.h
This compile-time file describes the controller hardware: installed add-on boards,
their counts, display support, and status LED wiring. Keep hardware-specific settings
here.

2. controller_config.json
This filesystem JSON contains physical port assignments and logical configuration:
servos, LEDs, sensors, switches, signals, level crossings, bridges, and speedometers.
The firmware supports up to 16 servos, 16 LEDs, 48 sensors, 24 switches, and 8 signals.

3. network_config.json
This filesystem JSON contains WiFi credentials, MQTT broker, logging, hostname,
and OTA password.

Setup
*****
Follow the following steps to setup the configuration:

1. Create a subfolder "my" in the "conf" directory. It is ignored by git.
2. Copy "controller_config.h" from "conf/default" into "conf/my" and set the
   installed hardware and status LED wiring.
3. Create a "data" directory in the MLC project directory. It is ignored by git.
   Keep configuration data and website assets separate:

   - "data/config/controller_config.json"
   - "data/config/network_config.json"
   - "data/web/framework.html"
   - "data/web/framework.css"
   - "data/web/framework.js"
   - "data/web/favicon.ico"
   - "data/web/mattze_head.jpg"
   - "data/web/about.html"
   - "data/web/about.js"
   - "data/web/network_config.html"
   - "data/web/controller_config.html"
   - "data/web/import_export.html"
   - "data/web/controller_config.js"

4. Copy the two JSON files from "data_example/config" into "data/config" and adapt
   them. Copy the web assets from "data_example/web" into "data/web".
5. Upload the filesystem with "pio run -t uploadfs".

MLC keeps a visible setup access point named "MLC-Setup-<controller-number>" available while it
runs. Connect with password "MattzoSetup" and open "http://192.168.4.1/" to edit and
save the network configuration. The page is served asynchronously and is also available
through the controller's IP address on its normal WiFi network. Select "Edit controller
configuration" for interactive controls to add and edit sensors, servos, switches,
signals, and other logical settings. Configure physical port assignments in Hardware;
functional device forms select the configured servo, LED, and sensor ports by their
pin mappings. The shared page shell is defined in `data/web/framework.html`; shared
styles and navigation/status helpers are in `framework.css` and `framework.js`, served
as static LittleFS assets. The controller editor's JavaScript is
`data/web/controller_config.js`. Use the Import / export page for separate network and
controller JSON uploads and downloads; uploads are validated before replacing the saved
file and restarting.
If either configuration is missing/invalid or the configured WiFi cannot be reached after five
15-second attempts, the setup AP remains available as the controller's only network.
Change the setup password in "lib/MCNetwork/ConfigurationPortal.cpp" if you need a
different default. The older C++ files under "conf/examples" are references for
converting existing installations; copy only hardware settings into controller_config.h.

Example files
*************
In addition to the default files, there is a bunch of example files that cover different wirings and applications.
Check them out if you have problems to setup more complicated stuff all by yourself.


Best practice for handling multiple configurations
**************************************************
The network_config.json is usually the same for all of your MattzoControllers, while
controller_config.h and controller_config.json are specific to each controller.

It is a good practice to have a folder somewhere with the configuration files that you frequently need.
As the "my" directory is ignored by git, it is a good practice to place them in this directory.
Before compiling, simply copy the specific configuration file over the my/controller_config.h file.
