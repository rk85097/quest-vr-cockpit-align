# CMake generated Testfile for 
# Source directory: C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool
# Build directory: C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool/BarcodeEdition/build/native
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
if(CTEST_CONFIGURATION_TYPE MATCHES "^([Dd][Ee][Bb][Uu][Gg])$")
  add_test([=[alignment]=] "C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool/BarcodeEdition/build/native/Debug/AlignmentTests.exe")
  set_tests_properties([=[alignment]=] PROPERTIES  _BACKTRACE_TRIPLES "C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool/CMakeLists.txt;43;add_test;C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Rr][Ee][Ll][Ee][Aa][Ss][Ee])$")
  add_test([=[alignment]=] "C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool/BarcodeEdition/build/native/Release/AlignmentTests.exe")
  set_tests_properties([=[alignment]=] PROPERTIES  _BACKTRACE_TRIPLES "C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool/CMakeLists.txt;43;add_test;C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Mm][Ii][Nn][Ss][Ii][Zz][Ee][Rr][Ee][Ll])$")
  add_test([=[alignment]=] "C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool/BarcodeEdition/build/native/MinSizeRel/AlignmentTests.exe")
  set_tests_properties([=[alignment]=] PROPERTIES  _BACKTRACE_TRIPLES "C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool/CMakeLists.txt;43;add_test;C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Rr][Ee][Ll][Ww][Ii][Tt][Hh][Dd][Ee][Bb][Ii][Nn][Ff][Oo])$")
  add_test([=[alignment]=] "C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool/BarcodeEdition/build/native/RelWithDebInfo/AlignmentTests.exe")
  set_tests_properties([=[alignment]=] PROPERTIES  _BACKTRACE_TRIPLES "C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool/CMakeLists.txt;43;add_test;C:/Users/krone/OneDrive/Desktop/MSFS 2024/CockpitAlignTool/CMakeLists.txt;0;")
else()
  add_test([=[alignment]=] NOT_AVAILABLE)
endif()
