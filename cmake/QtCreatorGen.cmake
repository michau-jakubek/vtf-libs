# ./cmake/QtCreatorGen.cmake

# Folder inside the build where (GENERATE) will dump the raw data from the targets
set(QT_GEN_TMP_DIR "${CMAKE_BINARY_DIR}/qtcreator_project_tmp")
file(MAKE_DIRECTORY "${QT_GEN_TMP_DIR}")

# Location of our Python script (it's in the same folder as this .cmake file!)
set(PYTHON_MERGE_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/QtCreatorMerge.py")

function(register_qtcreator_target TARGET_NAME)
    if(NOT GENERATE_QTCREATOR_FILES)
        return()
    endif()

    if(NOT TARGET ${TARGET_NAME})
        message(WARNING "[QtCreator Gen] Target '${TARGET_NAME}' doesn't exist!")
        return()
    endif()

    get_target_property(TGT_DIR ${TARGET_NAME} SOURCE_DIR)

    file(GENERATE 
        OUTPUT "${QT_GEN_TMP_DIR}/${TARGET_NAME}.files.raw"
        CONTENT "$<JOIN:$<TARGET_PROPERTY:${TARGET_NAME},SOURCES>,\n>\n"
    )

    file(GENERATE 
        OUTPUT "${QT_GEN_TMP_DIR}/${TARGET_NAME}.includes.raw"
        CONTENT "$<JOIN:$<TARGET_PROPERTY:${TARGET_NAME},INCLUDE_DIRECTORIES>,\n>\n"
    )

    file(GENERATE
        OUTPUT "${QT_GEN_TMP_DIR}/${TARGET_NAME}.dir.raw"
        CONTENT "${TGT_DIR}"
    )

    message(STATUS "[QtCreator Gen] Examined target: ${TARGET_NAME}")
endfunction()

function(finalize_qtcreator_project)
    if(NOT GENERATE_QTCREATOR_FILES)
        return()
    endif()

    set(OUTPUT_BASE "${CMAKE_SOURCE_DIR}/${GENERATE_QTCREATOR_FILES}")

    add_custom_target(generate_qtcreator_files
        #DEPENDS ${CMAKE_CURRENT_LIST_DIR}/QtCreatorMerge.py
        COMMAND python3 "${PYTHON_MERGE_SCRIPT}" "${QT_GEN_TMP_DIR}" "${CMAKE_SOURCE_DIR}" "${OUTPUT_BASE}"
        VERBATIM
        COMMENT "Merge project files for Qt Creator using Python..."
    )
endfunction()

