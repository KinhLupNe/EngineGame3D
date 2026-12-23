# Đóng gói một game thành thư mục và file .zip gửi cho người khác chạy được.
# build.cmd pack <tên> gọi file này với -DNAME, -DROOT (thư mục mã nguồn), -DBUILD (thư mục build).
set(GAME ${ROOT}/games/${NAME})
set(EXE ${BUILD}/games/${NAME}/${NAME}.exe)
if (NOT NAME MATCHES "^[A-Za-z0-9_-]+$" OR NOT EXISTS ${GAME} OR NOT EXISTS ${EXE})
    message(FATAL_ERROR "Không có game tên '${NAME}'")
endif ()
set(OUT ${ROOT}/out/pack/${NAME})
file(REMOVE_RECURSE ${OUT}) # bản đóng gói lần trước, không thì file đã bỏ khỏi assets vẫn còn
file(MAKE_DIRECTORY ${OUT})
file(COPY ${EXE} DESTINATION ${OUT})
if (EXISTS ${GAME}/assets) # chép từ mã nguồn, thư mục build có thể còn sót file cũ
    file(COPY ${GAME}/assets DESTINATION ${OUT} REGEX "\\.(cu[0-9]*|tmp)$" EXCLUDE)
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
file(COPY_FILE ${BUILD}/games/${NAME}/${NAME}.pdb ${OUT}.pdb)
file(SIZE ${OUT}.zip BYTES)
math(EXPR KB "${BYTES} / 1024")
message("Đã đóng gói ${NAME}, ${KB} KB:")
message("  ${OUT}.zip")
