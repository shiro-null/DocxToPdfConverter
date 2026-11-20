# CMake generated Testfile for 
# Source directory: C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1
# Build directory: C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/build-verify
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
if(CTEST_CONFIGURATION_TYPE MATCHES "^([Dd][Ee][Bb][Uu][Gg])$")
  add_test(WriterTests "C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/build-verify/Debug/WriterTests.exe")
  set_tests_properties(WriterTests PROPERTIES  WORKING_DIRECTORY "C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/build-verify/Debug" _BACKTRACE_TRIPLES "C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/CMakeLists.txt;80;add_test;C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Rr][Ee][Ll][Ee][Aa][Ss][Ee])$")
  add_test(WriterTests "C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/build-verify/Release/WriterTests.exe")
  set_tests_properties(WriterTests PROPERTIES  WORKING_DIRECTORY "C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/build-verify/Release" _BACKTRACE_TRIPLES "C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/CMakeLists.txt;80;add_test;C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Mm][Ii][Nn][Ss][Ii][Zz][Ee][Rr][Ee][Ll])$")
  add_test(WriterTests "C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/build-verify/MinSizeRel/WriterTests.exe")
  set_tests_properties(WriterTests PROPERTIES  WORKING_DIRECTORY "C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/build-verify/MinSizeRel" _BACKTRACE_TRIPLES "C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/CMakeLists.txt;80;add_test;C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Rr][Ee][Ll][Ww][Ii][Tt][Hh][Dd][Ee][Bb][Ii][Nn][Ff][Oo])$")
  add_test(WriterTests "C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/build-verify/RelWithDebInfo/WriterTests.exe")
  set_tests_properties(WriterTests PROPERTIES  WORKING_DIRECTORY "C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/build-verify/RelWithDebInfo" _BACKTRACE_TRIPLES "C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/CMakeLists.txt;80;add_test;C:/Users/Akama Asumi/Documents/Nerissa Roventcroft/covert_pdf-1/CMakeLists.txt;0;")
else()
  add_test(WriterTests NOT_AVAILABLE)
endif()
