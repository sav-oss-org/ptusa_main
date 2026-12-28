# Обёртка однопроцессного прогона main_test со случайным порядком
# тестов (ctest-тест main_test.shuffle_order в CMakeLists.txt).
# Вызывается как:
#   cmake -Dbinary=<путь к main_test> -Dfilter=<строка фильтра gtest> \
#       -P RunShuffledTests.cmake
#
# Порядок тестов задаёт сид. В режиме --gtest_brief=1 gtest сид не
# печатает, поэтому сид выбирается здесь (секунды эпохи по модулю
# 99999, как предел самого gtest), печатается в лог и передаётся
# через --gtest_random_seed; так порядок любого прогона можно
# повторить напечатанной командой.
#
# При сбое дополнительно печатаются имена упавших тестов (gtest
# печатает их строками "[  FAILED  ] Suite.Test" и в кратком режиме)
# и полная команда повтора.
#
# ctest показывает вывод теста только с ключом --output-on-failure
# (или -V); шаг CI использует --output-on-failure, поэтому при падении
# сид и отчёт о сбое попадают в лог конвейера.

if (NOT DEFINED binary OR NOT DEFINED filter)
    message(FATAL_ERROR "Variables binary and filter are required.")
endif()

# Сид в диапазоне [1, 99999]: значение 0 заставило бы gtest выбрать
# сид по времени, и напечатанный сид перестал бы соответствовать
# прогону.
string(TIMESTAMP seed_ts "%s")
math(EXPR seed "${seed_ts} % 99999 + 1")

set(gtest_args --gtest_shuffle --gtest_random_seed=${seed} --gtest_brief=1)
if (filter)
    list(APPEND gtest_args "--gtest_filter=${filter}")
endif()

message(STATUS "")
message(STATUS
    "Shuffle order seed: ${seed} (repeat this run's order with"
    " --gtest_random_seed=${seed}).")

execute_process(
    COMMAND "${binary}" ${gtest_args}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE stdout_text
    ERROR_VARIABLE stderr_text
    ECHO_OUTPUT_VARIABLE ECHO_ERROR_VARIABLE)

set(output "${stdout_text}${stderr_text}")

if (result EQUAL 0)
    return()
endif()

# Отчёт о сбое: имена упавших тестов и команда повтора. gtest печатает
# каждый упавший тест строкой "[  FAILED  ] Suite.Test"; на Linux её
# обрамляют ANSI-последовательности цвета, в том числе между скобками
# и именем, поэтому из вывода сначала вырезаются ANSI-последовательности.
string(ASCII 27 ESC)
set(ansi_seq "${ESC}\\[[0-9;]*m")
string(REGEX REPLACE "${ansi_seq}" "" plain_output "${output}")
string(REGEX MATCHALL
    "\\[  FAILED  \\] [A-Za-z0-9_./-]*[A-Za-z_][A-Za-z0-9_./-]*"
    failed_lines "${plain_output}")

set(failed_tests "")
foreach(line IN LISTS failed_lines)
    string(REGEX REPLACE "^\\[  FAILED  \\] " "" name "${line}")
    if (NOT name IN_LIST failed_tests)
        list(APPEND failed_tests "${name}")
    endif()
endforeach()

message("")
message("Shuffled order run failed with code ${result}.")
if (failed_tests)
    message("Failed tests:")
    foreach(name IN LISTS failed_tests)
        message("  ${name}")
    endforeach()
else()
    message("No failed test names were extracted; the process may have"
        " crashed before the summary.")
endif()
message("Repeat this exact order on the desk, from an empty working"
    " directory like the CTest run uses:")
message("  \"${binary}\" --gtest_shuffle --gtest_random_seed=${seed}"
    " --gtest_brief=1 --gtest_filter=${filter}")

message(FATAL_ERROR "Shuffled order run failed.")
