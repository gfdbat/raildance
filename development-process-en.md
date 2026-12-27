# Building a Digital Railway Station Layout That Fits in a Bookcase

[中文版](可嵌入书柜的数字化车站沙盘的开发流程.md)

This is a record of how I built my layout, and the approach can be extended to model railway layouts in general. It is shared for people who genuinely love railways. **This project is released under the CC BY-NC 4.0 license, and direct commercial use is prohibited. For commercial use, please contact the author for authorization.**

**Risk warning:** This project involves risks including burns, short circuits, fire and corrosion. If you plan to build it, make sure you fully understand these risks and accept responsibility for them yourself.

The build is divided into two main parts: the electronics and the model. The process is for reference only and does not represent the final result.

The consumables bought for this project cost less than CNY 500 in total. Counting only what was actually used, the cost was about CNY 300. Tools for building the model and the electronics are not included.

> Labels inside the figures are in Chinese. Product brands and Taobao shop names are given in pinyin with the original Chinese name, so that you can search for them.

# A Planning and Modeling

## A.1 Choosing the Site

I chose an area of about 50 × 120 m at the north end of Xingtai Station, for these reasons:

- It suits the 76 × 26 cm space available on one bookcase shelf.

- The 120 m stretch at the north end includes both the platform ends and ordinary platform scenery, open-air as well as canopy-covered, which gives a variety of styles.

- The 50 m east-west span covers two platform structures and 7 tracks, combining platform scenes with a yard. The large number of tracks also leaves room for more rolling stock.

![Satellite view of the site](图片和附件/image%2019.png)

*Image source: Google Maps*

![Station track table](图片和附件/image%2022.png)

*Image source: Wikipedia*

## A.2 CAD Modeling

Using satellite imagery and photos collected from Xiaohongshu (RedNote) and other platforms (many thanks to everyone who posts these records of daily life), I made an initial CAD model to work out which materials to use and how to build everything.

### A.2.1 2D Modeling in Drawio

![2D layout plan in Drawio](图片和附件/image%2034.png)

I planned the layout's floor plan in Drawio. To give the layout more depth and richness, I took some artistic license with the real buildings. The scale is 10 pt in Drawio = 1 mm on the layout.

From top (east) to bottom (west), the plan shows Platform 1, three tracks, Platforms 2 and 3, and four tracks. Tracks 1 and 2 are the southbound (down) lines, Tracks 3 and 4 are the northbound (up) lines, and Tracks 5 and above are storage tracks in the yard.

Platform 1 is a high-level platform, Platform 2 is a low-level platform, and Platform 3 is a high-level platform. Platforms 2 and 3 are connected by stairs.

The left (north) side of each platform is open-air, with street lamps. The right (south) side is covered by a canopy, with white ceiling lights and a display showing train information.

### A.2.2 3D Modeling in Blender

Based on the Drawio plan, I used AI to build a 3D model in Blender and rendered the approximate shape of the target layout. The overhead catenary is not implemented: it would be fairly complex, its stability after installation is doubtful, and it would get in the way when placing trains.

![3D rendering in Blender](图片和附件/image%209.png)

![3D rendering in Blender](图片和附件/image%2028.png)

## A.3 Electronics Design

To make the layout more realistic and support night-time lighting scenes, I designed an electronic lighting and display system. Its features include:

- SMD LEDs simulating the white ceiling lights on the platforms

- Bi-color LEDs simulating the signal lights on the platforms

- Street lamps on the open-air platforms

- Micro OLED screens simulating the platform displays, showing train numbers and other information

- Control of all the above functions from a mobile phone

- Internal wiring, with no exposed wires or controllers

**Power supply.** The main supply is 12 V DC. My bookcase has cabinet lights with a matching 12 V power supply that provides an XH2.54 connector, so I planned to power the layout's electronics from that connector. This way the layout can also be powered and lit up once it is placed in the bookcase.

**Main control board.** I chose the ESP32-C3 SuperMini as the main control board. It is attractively priced and tiny enough to hide inside Platform 1. It has Wi-Fi for control from a phone, and its computing power, storage and number of GPIOs meet the requirements.

**Power board.** The system has many LEDs, so I designed a separate power supply PCB. It provides more current, as well as voltages that some components need but the ESP32 board does not supply, such as the 7.2 V required by the OLED screens. It takes 12 V DC as input and provides 3.3 V, 5 V and 7.2 V DC. It is also hidden inside Platform 1, side by side with the main control board.

**Display and adapter board.** OLED modules that expose only a 4-pin I2C interface are too large to hide inside the canopy. This design therefore uses an 8-pin OLED screen with an FPC (flexible printed circuit) connector, plus an adapter board carrying the capacitors and resistors that is hidden in the canopy. The adapter converts 8 pins to 5 pins, and the wires then run through a canopy column to the main control board.

The top-level logical connections are shown below:

![Top-level connection diagram](图片和附件/image%2023.png)

### A.3.1 Power Board Design

I designed the power board in JLCEDA (嘉立创EDA, known internationally as EasyEDA). It mainly contains a bridge rectifier circuit (so the XH2.54 connector works whichever way round it is plugged in), a main switch, a 12 V to 5 V step-down circuit for the ESP32, a 12 V to 3.3 V step-down circuit for the LEDs, and the LED switching circuits.

![Power board design](图片和附件/image%2017.png)

![Power board design](图片和附件/image%2031.png)

### A.3.2 OLED Adapter Board Design

I designed the adapter board with reference to the OLED screen's specification. It converts the 8-pin I2C interface to a 5-pin I2C interface (3.3 V, 7.2 V, GND, SDA, SCL) and includes pull-up resistors on the SDA and SCL lines. The schematic is:

![OLED adapter board design](图片和附件/image%2021.png)

![OLED adapter board design](图片和附件/image%2026.png)

# B Assembly and Construction

## B.1 Electronics

### B.1.1 Bill of Materials

|**Item**|**Taobao shop**|**Price (CNY)**|**Quantity**|
|---|---|---|---|
|Main control board: ESP32-C3 SuperMini|Xinwei (欣薇)|10.6|1|
|Power board and OLED adapter board PCBs|JLC (嘉立创)|0|1|
|0.49-inch 8-pin plug-in OLED screen, 64 × 32 pixels|Jinyichen (金逸晨)|3.56|2|
|Street lamp model, No. 4, warm white, 3 V|Fangcunjing (方寸景)|3.88|3|
|White SMD LEDs and red/green bi-color LEDs|Taiyangxun (泰阳讯)|10.58|1|

### B.1.2 Build Process

First, solder and test the power board:

![Soldered power board](图片和附件/image%2024.png)

Solder the OLED adapter board and connect the OLED screen. Run the wires from the 5-pin side through a platform column (made from two 1 mm thick column pieces with the inside hollowed out) to make the display assembly:

![Making the display assembly](图片和附件/image%2033.png)

![Making the display assembly](图片和附件/image%2016.png)

Take a pair of parallel power and ground wires and strip short sections at equal intervals (I burned off the insulation with a lighter). Bridge a 1206 SMD LED across the two wires at each stripped section and solder it in place, then secure the solder joints with silicone rubber to prevent open or short circuits. Run the wires at one end through a platform column.

![Ceiling light strip](图片和附件/image%2032.png)

Use common-ground red/green bi-color LEDs as the platform signal lights, and solder them to make the signal light assemblies.

![Soldered bi-color LED](图片和附件/image%2014.png)

![Signal light assembly](图片和附件/image%201.png)

## B.2 Model

### B.2.1 Bill of Materials

|**Item**|**Taobao shop**|**Price (CNY)**|**Quantity**|
|---|---|---|---|
|PVC foam board, 5/3/2/1 mm|Jimuwu (吉木屋)|30|1|
|Custom cutting die for platform columns|Hecheng Daomo (和诚刀模)|25|1|
|Coated paper for the paving|Xieluo (携罗)|10|1|
|Xianfeng (先锋) New Type III N scale track|Xiju Huoche Moxing (西局火车模型)|216|1|
|Paints|/|54+13.45+9.88+13.45+18.52|1|
|Railing model|Liangzi Moxing (亮子模型)|9.1|1|
|Ballast and white glue|MINICITY, Fangcunjing (方寸景)|48+10|1|

### B.2.2 Build Process

The whole model is built on a sheet of double-wall corrugated cardboard. The main parts are made from PVC foam board cut with a hobby knife.

![Corrugated cardboard base](图片和附件/image%2010.png)

The platforms are 1 cm high, made by stacking two layers of 5 mm foam board. This makes it easy to cut wiring channels in between and to create the height difference between Platforms 2 and 3. The platform surface is covered with coated paper, with the platform paving and the edge paving printed separately. After cutting the paper to size, score the paving joints with a tip that is not too sharp, then stick the paper to the foam board and spray it with Dewu (得物) matte varnish. Next, apply Siteli (司特力) water-based panel line wash in dark gray. Paint the wall between Platforms 2 and 3 with Qiuzhang (酋长) BT100N white water-based primer, then use BT2058 matte deep scarlet and masking tape to paint the red line at the bottom. For the platform edges, mix a gray-blue from Xingying (星影) GT60 and GT10 and Qiuzhang BT2085 matte blue-gray, and paint it on by hand. You can lightly brush some weathering powder over the platform surface to make the gaps between the tiles more visible and add an aged look.

![Platform surface](图片和附件/image.png)

![Platforms](图片和附件/image%207.png)

Then make the stair assemblies that sit on Platform 2. The process is similar to that for the platforms, except that the stair shape is carved with a hobby knife.

![Stair assembly](图片和附件/image%2012.png)

For the railings between the high-level and low-level platforms, I used a 9 mm railing from the Taobao shop Liangzi Moxing (亮子模型), because I could not find a low-cost way to make railings myself. At 9 mm they are a little too tall, so I filed about 2 mm off the top. I painted them with Qiuzhang BT2085 matte blue-gray, then attached them to the platform section by section with U glue (U胶).

![Railings between the platforms](图片和附件/image%2015.png)

For the platform columns, I chose to cut them directly from foam board with a cutting die, which I had custom-made on Taobao. Ordinary columns are pressed directly from 2 mm board. Columns that carry wires are pressed as two pieces of 1 mm board, which are glued together after the wires are laid. Paint them with Qiuzhang GT10 gray, with a ring of GT40 dark gray around the base.

![Custom cutting die](图片和附件/image%2027.png)

For the track, I bought Xianfeng (先锋) New Type III N scale track. To weather the rails, first apply a coat of Tamiya LP-17 brown, then a coat of Siteli rust brown. I then bought a No. 206 rock-gray acrylic paint from the shop Miaomiaomi Shouhuiguan (喵喵米手绘馆) to color the concrete sleepers (ties), because the original finish did not look realistic enough to me.

![Weathered track](图片和附件/image%2030.png)

## B.3 Final Assembly

Make small holes in the surface of Platform 3. Pass the wires of the street lamps, signal light assemblies, display assembly and ceiling light assembly through the holes and bring them together in the middle. The ground wire of each signal light has a 100 Ω resistor in series, although you can also adjust the brightness later with PWM dimming. For all wire connections, I stripped the wires, twisted the two conductors together, soldered them and wrapped the joint in silicone rubber. Wires of the same type can be soldered together to reduce the total number of wires.

![Wiring under Platform 3](图片和附件/image%2011.png)

Carve wiring channels into the high-level side of the Platform 2 base board, place Platform 3 on top, and pull the wires out. Carve a channel about 2 cm wide into the corrugated cardboard, lay the wires in it, and route them to the main control board's position at Platform 1. The main control board and the power board sit side by side under the floor in the middle of Platform 1.

![Wiring channels](图片和附件/image%2013.png)

First solder the wires from Platform 2 to the corresponding positions on the main control board and the power board. Platform 1 is handled in a similar way: solder the wires from its assemblies to the corresponding positions on the PCBs. Remember to hollow out enough height under Platform 1 beforehand for both boards to fit inside (I did not expect the slide switch to be the tallest component in the whole electronic system). The end result is rather messy, probably because there are so many peripherals in such a tight space. This could be improved later.

![Wires soldered to the boards](图片和附件/image%2020.png)

At this point the electronics should be working. I covered all the solder joints in the main control area with silicone rubber to prevent short and open circuits.

![Solder joints protected with silicone rubber](图片和附件/image%2035.png)

Then, following the design drawing, glue the remaining platform columns to the floor with foam board glue, after first cutting a very shallow hole in the floor for each one.

![Installing the platform columns](图片和附件/image%208.png)

Place the track in position on the layout. First, bend staples with tweezers and push them into the corrugated cardboard to hold the track, with a drop of glue where each one goes in. Then fix some of the sleepers with drops of U glue.

![Fixing the track](图片和附件/image%2025.png)

I used two kinds of ballast: coral red from MINICITY and gray from Fangcunjing (方寸景). Tracks 1, 2 and 3 use a 1:1 mix, and the others use a 1:2 mix. Once the ballast is laid, spray it with diluted white glue to fix it. While spraying, use paper to cover anything you do not want sprayed, such as the platforms.

![Laying the ballast](图片和附件/image%2029.png)

Then pull the ceiling light strip parallel to the platform and glue each section to the columns.

![Installing the ceiling light strip](图片和附件/image%204.png)

Bend the display's flat cable and glue it to the platform. Then paint the adapter board, wires and other parts in the same grayish white as the columns.

![Painting the display assembly](图片和附件/image%206.png)

Attach two white horizontal strips along the edges of the columns.

![White strips along the columns](图片和附件/image%2018.png)

Make the canopies from 1 mm foam board. Add a raised section where the display adapter board sits, to make room for it. (I left too much wire around the adapter board, so this part did not turn out well. With less wire, the adapter board can be hidden directly inside and the canopy needs no special treatment.) Then paint the canopy with GT60 dark gray.

![Making the canopy](图片和附件/image%203.png)

Simply rest the canopies on the columns. I did not glue them to the platform columns, so they can be removed at any time.

![Canopies in place](图片和附件/image%205.png)

The layout is now essentially finished. To flash the software, disconnect the 12 V supply from the power board, connect a USB-C cable to the main control board, and flash it from a PC. AI is already very capable of writing software, so I will not go into how to write it here. Just tell it what functions you want. You can refer to my design in this project.

![USB-C port for flashing and debugging](图片和附件/image%202.png)

# C Discussion

There is still plenty of room for improvement, for example in the handling of details and in color accuracy.

As for running trains, at present I can only touch a Tomix controller to one section of track and control the rolling stock on that section.

- A feature that could be added later: have the power board provide 7 adjustable DC outputs, one for each of the 7 tracks, so that the model trains can keep their lights on constantly or run short distances.
