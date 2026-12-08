cmake_minimum_required(VERSION 3.20)
project(EmpireDotaRules LANGUAGES CXX)

add_library(EmpireDotaRules STATIC
    Source/EmpireDota/Private/Rules/MatchRules.cpp
)
target_include_directories(EmpireDotaRules PUBLIC Source/EmpireDota/Public)
target_compile_features(EmpireDotaRules PUBLIC cxx_std_20)

function(empire_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
endfunction()

empire_enable_warnings(EmpireDotaRules)

include(CTest)
if(BUILD_TESTING)
    add_executable(EmpireDotaRulesTests Tests/MatchRulesTests.cpp)
    target_include_directories(EmpireDotaRulesTests PRIVATE Source/EmpireDota/Private)
    target_link_libraries(EmpireDotaRulesTests PRIVATE EmpireDotaRules)
    empire_enable_warnings(EmpireDotaRulesTests)

    foreach(scenario IN ITEMS
        lobby_locks
        five_seat_starter
        shared_spending
        research_scopes
        per_seat_research
        dual_barracks_slots
        starter_infantry_reserve
        population_and_cancellation
        farmer_and_disconnect
        match_outcome
        room_rejoin_and_rematch
        solo_rules_loop
    )
        add_test(NAME ${scenario} COMMAND EmpireDotaRulesTests ${scenario})
    endforeach()
endif()
