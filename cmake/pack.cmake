# Đóng gói một game thành thư mục và file .zip gửi cho người khác chạy được.
# build.cmd pack <tên> gọi file này với -DNAME, -DROOT (thư mục mã nguồn), -DBUILD (thư mục build).
set(GAME ${ROOT}/games/${NAME})
set(PROGRAMS ${NAME}_terminal ${NAME}_do_hoa) # một bản chạy trong terminal, một bản trong cửa sổ đồ họa
if (NOT NAME MATCHES "^[A-Za-z0-9_-]+$" OR NOT EXISTS ${GAME} OR NOT EXISTS ${BUILD}/games/${NAME}/${NAME}_terminal.exe)
    message(FATAL_ERROR "Không có game tên '${NAME}'")
endif ()
set(OUT ${ROOT}/out/pack/${NAME})
file(REMOVE_RECURSE ${OUT}) # bản đóng gói lần trước, không thì file đã bỏ khỏi assets vẫn còn
file(MAKE_DIRECTORY ${OUT})
foreach (PROGRAM ${PROGRAMS})
    file(COPY ${BUILD}/games/${NAME}/${PROGRAM}.exe DESTINATION ${OUT})
endforeach ()
if (EXISTS ${GAME}/assets) # chép từ mã nguồn, thư mục build có thể còn sót file cũ
    file(COPY ${GAME}/assets DESTINATION ${OUT} REGEX "\\.(cu[0-9]*|tmp)$" EXCLUDE)
endif ()

# Terminal vẽ bằng GPU, lấy từ Windows Terminal trên máy viết game. Gửi kèm thì máy người chơi nào
# cũng dùng đúng nó, khỏi phải cài Windows Terminal.
if (EXISTS ${BUILD}/games/${NAME}/gpu-console/OpenConsole.exe)
    file(COPY ${BUILD}/games/${NAME}/gpu-console/OpenConsole.exe DESTINATION ${OUT}/gpu-console)
else ()
    execute_process(COMMAND powershell -NoProfile -Command
            "(Get-AppxPackage Microsoft.WindowsTerminal | Where-Object { [version]$_.Version -ge [version]'1.24' } | Select-Object -First 1).InstallLocation"
            OUTPUT_VARIABLE TERMINAL OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if (TERMINAL AND EXISTS "${TERMINAL}/OpenConsole.exe")
        file(MAKE_DIRECTORY ${OUT}/gpu-console)
        file(COPY_FILE "${TERMINAL}/OpenConsole.exe" ${OUT}/gpu-console/OpenConsole.exe)
    else ()
        message(WARNING "Máy này không có Windows Terminal từ 1.24, nên bản gửi đi không kèm terminal vẽ bằng GPU")
    endif ()
endif ()

# giấy phép của các thư viện đòi phải đi kèm
file(COPY ${ROOT}/THIRD_PARTY.md DESTINATION ${OUT}/licenses)
file(GLOB LICENSES ${ROOT}/third_party/*/LICENSE*)
foreach (FILE ${LICENSES})
    cmake_path(GET FILE PARENT_PATH FOLDER)
    cmake_path(GET FOLDER FILENAME LIBRARY)
    file(COPY_FILE ${FILE} ${OUT}/licenses/${LIBRARY}.txt)
endforeach ()

file(REMOVE ${OUT}.zip)
execute_process(COMMAND ${CMAKE_COMMAND} -E tar cf ${OUT}.zip --format=zip ${NAME}
        WORKING_DIRECTORY ${ROOT}/out/pack COMMAND_ERROR_IS_FATAL ANY)
# File này không gửi đi. Giữ lại để mở sap.dmp của người chơi mà vẫn thấy sập ở dòng nào.
foreach (PROGRAM ${PROGRAMS})
    file(COPY_FILE ${BUILD}/games/${NAME}/${PROGRAM}.pdb ${ROOT}/out/pack/${PROGRAM}.pdb)
endforeach ()
file(SIZE ${OUT}.zip BYTES)
math(EXPR KB "${BYTES} / 1024")
message("Đã đóng gói ${NAME}, ${KB} KB:")
message("  ${OUT}.zip")
