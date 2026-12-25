# MIT License
#
# Copyright (c) 2024-2026 The OneLuaPro project authors.
#
# Permission is hereby granted, free of charge, to any person obtaining a copy of
# this software and associated documentation files (the "Software"), to deal in
# the Software without restriction, including without limitation the rights to
# use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
# the Software, and to permit persons to whom the Software is furnished to do so,
# subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
# ------------------------------------------------------------------------------
# lua4882.dll with a simulated driver instead of ni4882.obj. Is not installed.
add_library(lua4882_sim SHARED ../src/lua4882.c sim_ni4882.c)
target_include_directories(lua4882_sim PRIVATE ${LIBLUA_INCLUDEDIR} ${NI4882_INCDIR})
target_compile_options(lua4882_sim PRIVATE /D_WINDLL /D_WIN32 /D_CRT_SECURE_NO_WARNINGS)
target_link_directories(lua4882_sim PRIVATE ${LIBLUA_LIBDIR})
target_link_libraries(lua4882_sim PRIVATE liblua.lib)
# Same file name as the real module, therefore folders of its own
set_target_properties(lua4882_sim PROPERTIES
  OUTPUT_NAME lua4882
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sim"
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sim")

# lua.exe of the installation that lua4882 is built for
find_program(LUA4882_TEST_LUA lua
  HINTS "${LIBLUA_INSTALLDIR}/bin" "${LIBLUA_LIBDIR}/../bin"
  DOC "lua.exe for the tests")
if(NOT LUA4882_TEST_LUA)
  message(FATAL_ERROR "lua.exe not found, set LUA4882_TEST_LUA to its path.")
endif()
add_test(NAME lua4882
  COMMAND "${LUA4882_TEST_LUA}" "${CMAKE_CURRENT_SOURCE_DIR}/test_lua4882.lua"
  "$<TARGET_FILE_DIR:lua4882_sim>")
