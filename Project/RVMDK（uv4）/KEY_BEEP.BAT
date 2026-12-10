SET PATH=C:\Keil_v5\ARM\ARMCC\Bin;C;C:\Users\16433\Desktop\WorkBuddy\versions\5.12.3\resources\app.asar.unpacked\cli\vendor\sandbox-center-runtime-kit\shim\safe-bin;C:\Users\16433\.workbuddy\binaries\node\versions\22.23.4-6;C:\Users\16433\.workbuddy\binaries\node\versions\.locks;C:\Users\16433\.workbuddy\binaries\python\versions\3.13.12;C:\Users\16433\.workbuddy\binaries\node\cli-connector-packages;C:\Users\16433\.workbuddy\binaries\python\envs\default\Scripts;C:\Users\16433\.workbuddy\external-packages\pdf-cli;C;C:\Users\16433\Desktop\WorkBuddy\versions\5.12.3\resources\app.asar.unpacked\cli\vendor\sandbox-center-runtime-kit\shim\safe-bin;C:\Users\16433\Desktop\WorkBuddy\versions\5.12.3\resources\vendor\PortableGit\mingw64\bin;C:\Users\16433\Desktop\WorkBuddy\versions\5.12.3\resources\vendor\PortableGit\usr\bin;C:\Users\16433\bin;C:\Users\16433\Desktop\WorkBuddy\versions\5.12.3\resources\app.asar.unpacked\cli\vendor\sandbox-center-runtime-kit\shim\safe-bin;C:\Users\16433\.workbuddy\plugins\cache\workbuddy-builtin\weixinpay\1.11.107\bin;C:\Users\16433\.workbuddy\binaries\node\versions\22.23.4-6;C:\Users\16433\.workbuddy\binaries\node\versions\.locks;C:\Users\16433\.workbuddy\binaries\python\versions\3.13.12;C:\Users\16433\.workbuddy\binaries\node\cli-connector-packages;C:\Users\16433\.workbuddy\binaries\python\envs\default\Scripts;C:\Users\16433\.workbuddy\external-packages\pdf-cli;C:\Users\16433\.workbuddy\binaries\node\versions\22.23.4-6;C:\Users\16433\.workbuddy\binaries\node\versions\.locks;C:\WINDOWS\system32;C:\WINDOWS;C:\WINDOWS\System32\Wbem;C:\WINDOWS\System32\WindowsPowerShell\v1.0\;C:\WINDOWS\System32\OpenSSH\;C:\Program Files\NVIDIA Corporation\NVIDIA App\NvDLISR;C:\Program Files (x86)\NVIDIA Corporation\PhysX\Common;C:\Program Files\Git\cmd;C:\Users\16433\AppData\Local\Microsoft\WindowsApps;D:\Microsoft VS Code\bin;D:\Microsoft VS Code\bin\copilot-shim;C:\Users\16433\.workbuddy\binaries\PortableGit\versions\1.3.0\bin;C:\Users\16433\.workbuddy\binaries\PortableGit\versions\1.3.0\usr\bin
SET ARMCC5_ASMOPT=--diag_suppress=9931
SET ARMCC5_CCOPT=--diag_suppress=9931
SET ARMCC5_LINKOPT=--diag_suppress=9931
SET CPU_TYPE=STM32F103ZE
SET CPU_VENDOR=STMicroelectronics
SET UV2_TARGET=KEY_BEEP
SET CPU_CLOCK=0x00B71B00
"C:\Keil_v5\ARM\ARMCC\Bin\ArmAsm" --Via "..\..\output\startup_stm32f10x_hd._ia"
"C:\Keil_v5\ARM\ARMCC\Bin\ArmCC" --Via "..\..\output\core_cm3.__i"
"C:\Keil_v5\ARM\ARMCC\Bin\ArmCC" --Via "..\..\output\system_stm32f10x.__i"
"C:\Keil_v5\ARM\ARMCC\Bin\ArmCC" --Via "..\..\output\stm32f10x_rcc.__i"
"C:\Keil_v5\ARM\ARMCC\Bin\ArmCC" --Via "..\..\output\misc.__i"
"C:\Keil_v5\ARM\ARMCC\Bin\ArmCC" --Via "..\..\output\stm32f10x_gpio.__i"
"C:\Keil_v5\ARM\ARMCC\Bin\ArmCC" --Via "..\..\output\app_main.__i"
"C:\Keil_v5\ARM\ARMCC\Bin\ArmCC" --Via "..\..\output\bsp_key_beep.__i"
"C:\Keil_v5\ARM\ARMCC\Bin\ArmLink" --Via "..\..\Output\Hex_KEYBEEP.lnp"
"C:\Keil_v5\ARM\ARMCC\Bin\fromelf.exe" "..\..\Output\Hex_KEYBEEP.axf" --i32combined --output "..\..\Output\Hex_KEYBEEP.hex"
