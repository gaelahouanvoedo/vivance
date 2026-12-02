add_executable(AfriLife
    src/main.cpp
    src/Game.cpp
    src/SaveSystem.cpp
    src/Stage3D.cpp
    src/Screens.cpp
    src/CasScreen.cpp
    src/CasTattoos.cpp
    src/SchoolText.cpp
    src/SchoolApp.cpp
    src/cas/Appearance.cpp
    src/cas/Catalog.cpp
    src/cas/CharacterAssembly.cpp
    src/cas/NameBank.cpp
    src/cas/Tattoos.cpp
    src/sim/Personality.cpp
    src/sim/Relationships.cpp
    src/sim/Economy.cpp
    src/sim/Ledger.cpp
    src/sim/Transport.cpp
    src/sim/GameClock.cpp
    src/sim/Scheduler.cpp
    src/sim/Careers.cpp
    src/sim/Recruiting.cpp
    src/sim/TimeSession.cpp
    src/sim/School.cpp
    src/sim/Aging.cpp
    src/sim/Needs.cpp
    src/sim/Weather.cpp
    src/sim/Utilities.cpp
    src/sim/Emotions.cpp
    src/sim/Social.cpp
    src/sim/Messaging.cpp
    src/sim/FourInRow.cpp
    src/sim/Quiz.cpp
    src/PhoneApps.cpp
    src/PhoneApps2.cpp
    src/PhoneApps3.cpp
    src/sim/Banking.cpp
    src/sim/SocialFeed.cpp
    src/sim/Ludo.cpp
    src/sim/Billiards.cpp
    src/sim/MiniGames.cpp
    src/sim/StockMarket.cpp
    src/sim/Blink.cpp
    src/sim/EGov.cpp
    src/BlinkApp.cpp
    src/EGovApp.cpp
    src/NewsApp.cpp
    src/CrashReport.cpp
    src/sim/News.cpp
    src/sim/CityCouples.cpp
    src/sim/Families.cpp
    src/sim/Household.cpp
    src/sim/Ventures.cpp
    src/sim/LifeApps.cpp
    src/sim/WorldLife.cpp
    src/sim/CityEconomy.cpp
    src/sim/Relations.cpp
    src/RelationsLife.cpp
    src/sim/Shift.cpp
    src/live/Service.cpp
    src/WorkShift.cpp
    src/SaveDiff.cpp
    src/sim/Autonomy.cpp
    src/world/Neighborhood.cpp
    src/world/RoadNetwork.cpp
    src/world/CityWalk.cpp
    src/world/NeighborhoodView.cpp
    src/world/SkyTuning.cpp
    src/NeighborhoodScreen.cpp
    src/build/Blueprint.cpp
    src/build/NavGrid.cpp
    src/build/Collision.cpp
    src/build/StarterHouse.cpp
    src/live/LiveMode.cpp
    src/live/Townies.cpp
    src/live/HeldProps.cpp
    src/live/Food.cpp
    src/build/BuildCatalog.cpp
    src/build/LotView.cpp
    src/LotScreen.cpp
    src/CityLife.cpp
    src/HouseholdLibrary.cpp
    src/Settings.cpp
    src/FamilyShowcase.cpp
    src/SettingsPanel.cpp
    src/i18n/Localization.cpp
    src/i18n/WorldText.cpp)
target_link_libraries(AfriLife PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(AfriLife PRIVATE src)
target_compile_definitions(AfriLife PRIVATE AFL_VERSION="${PROJECT_VERSION}")
target_compile_options(AfriLife PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
# Exécutable autonome : runtime C++ lié statiquement, aucune DLL à distribuer à côté.
target_link_options(AfriLife PRIVATE ${AFL_STATIC_LINK})

afl_add_shaders(AfriLife
    ${CMAKE_SOURCE_DIR}/shaders/fullscreen.vert
    ${CMAKE_SOURCE_DIR}/shaders/backdrop.frag
    ${CMAKE_SOURCE_DIR}/shaders/sky.frag
    ${CMAKE_SOURCE_DIR}/shaders/post_ao.frag
    ${CMAKE_SOURCE_DIR}/shaders/post_down.frag
    ${CMAKE_SOURCE_DIR}/shaders/post_up.frag
    ${CMAKE_SOURCE_DIR}/shaders/post_composite.frag
    ${CMAKE_SOURCE_DIR}/shaders/post_fxaa.frag
    ${CMAKE_SOURCE_DIR}/shaders/post_taa.frag
    ${CMAKE_SOURCE_DIR}/shaders/shadow.frag
    ${CMAKE_SOURCE_DIR}/shaders/shadow_color.frag
    ${CMAKE_SOURCE_DIR}/shaders/ui.vert
    ${CMAKE_SOURCE_DIR}/shaders/ui.frag
    ${CMAKE_SOURCE_DIR}/shaders/mesh.vert
    ${CMAKE_SOURCE_DIR}/shaders/mesh.frag
    ${CMAKE_SOURCE_DIR}/shaders/color.vert
    ${CMAKE_SOURCE_DIR}/shaders/color.frag
    ${CMAKE_SOURCE_DIR}/shaders/outline.vert
    ${CMAKE_SOURCE_DIR}/shaders/outline.frag
    ${CMAKE_SOURCE_DIR}/shaders/mosaic.vert
    ${CMAKE_SOURCE_DIR}/shaders/mosaic.frag)

# Tests de la logique de jeu (sans fenêtre ni GPU) : ctest --test-dir build/debug
add_executable(afl_game_tests
    tests/relationships_test.cpp
    src/sim/Relationships.cpp
    src/sim/Personality.cpp
    src/i18n/Localization.cpp)
target_link_libraries(afl_game_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_game_tests PRIVATE src)
target_compile_options(afl_game_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_game_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME relationships COMMAND afl_game_tests)

add_executable(afl_build_tests tests/blueprint_test.cpp src/build/Blueprint.cpp src/build/NavGrid.cpp src/build/StarterHouse.cpp)
target_link_libraries(afl_build_tests PRIVATE nlohmann_json::nlohmann_json glm::glm)
target_include_directories(afl_build_tests PRIVATE src)
target_compile_definitions(afl_build_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_build_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_options(afl_build_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME blueprint COMMAND afl_build_tests)

add_executable(afl_collision_tests tests/collision_test.cpp src/build/Collision.cpp src/build/Blueprint.cpp)
target_link_libraries(afl_collision_tests PRIVATE nlohmann_json::nlohmann_json glm::glm)
target_include_directories(afl_collision_tests PRIVATE src)
target_compile_options(afl_collision_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_collision_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME collision COMMAND afl_collision_tests)

# Objets tenus : doigts arrêtés à la surface des objets, points d'attache, formes de contact, vrai props.xml.
add_executable(afl_grip_tests tests/grip_test.cpp src/live/HeldProps.cpp)
target_link_libraries(afl_grip_tests PRIVATE afl_engine)
target_include_directories(afl_grip_tests PRIVATE src)
target_compile_definitions(afl_grip_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_grip_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_grip_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME grip COMMAND afl_grip_tests)

# Options d'affichage : résolution dynamique, échelle de rendu, préréglages, anciens réglages.
add_executable(afl_display_tests tests/display_test.cpp src/Settings.cpp)
target_link_libraries(afl_display_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_display_tests PRIVATE src)
target_compile_options(afl_display_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_display_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME display COMMAND afl_display_tests)

# Vie de la ville hors de l'écran : choix selon besoins, goûts, heure, météo, argent ; trajets, paiements, rattrapage.
add_executable(afl_families_tests tests/families_test.cpp src/sim/Families.cpp src/sim/WorldLife.cpp src/sim/Household.cpp src/sim/School.cpp src/sim/Needs.cpp
               src/sim/Ledger.cpp src/sim/Transport.cpp src/sim/Social.cpp)
target_link_libraries(afl_families_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_families_tests PRIVATE src)
target_compile_definitions(afl_families_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_families_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_families_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME families COMMAND afl_families_tests)

add_executable(afl_worldlife_tests tests/worldlife_test.cpp src/sim/WorldLife.cpp src/sim/Household.cpp src/sim/School.cpp src/sim/Needs.cpp src/sim/Ledger.cpp src/sim/Transport.cpp)
target_link_libraries(afl_worldlife_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_worldlife_tests PRIVATE src)
target_compile_definitions(afl_worldlife_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_worldlife_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_worldlife_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME worldlife COMMAND afl_worldlife_tests)

# Économie des habitants et du personnel : vie courante, entreprises, crédits, Bourse, achats et reventes, jour par jour.
add_executable(afl_cityeconomy_tests tests/cityeconomy_test.cpp src/sim/CityEconomy.cpp src/sim/WorldLife.cpp src/sim/Household.cpp src/sim/School.cpp src/sim/StockMarket.cpp
               src/sim/Needs.cpp src/sim/Ledger.cpp src/sim/Transport.cpp)
target_link_libraries(afl_cityeconomy_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_cityeconomy_tests PRIVATE src)
target_compile_definitions(afl_cityeconomy_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_cityeconomy_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_cityeconomy_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME cityeconomy COMMAND afl_cityeconomy_tests)

# Relations vivantes : souvenirs, brouilles et excuses, paliers, invitations et rendez-vous.
add_executable(afl_relations_tests tests/relations_test.cpp src/sim/Relations.cpp src/sim/Social.cpp)
target_link_libraries(afl_relations_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_relations_tests PRIVATE src)
target_compile_definitions(afl_relations_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_relations_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_relations_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME relations COMMAND afl_relations_tests)

# Comparateur de sauvegardes (contrôle --controle-sauvegarde : sauvegarder puis recharger = identique).
add_executable(afl_savediff_tests tests/savediff_test.cpp src/SaveDiff.cpp)
target_link_libraries(afl_savediff_tests PRIVATE nlohmann_json::nlohmann_json)
target_include_directories(afl_savediff_tests PRIVATE src)
target_compile_options(afl_savediff_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_options(afl_savediff_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME savediff COMMAND afl_savediff_tests)

add_executable(afl_transport_tests tests/transport_test.cpp src/world/RoadNetwork.cpp src/sim/Transport.cpp src/sim/Ledger.cpp)
target_link_libraries(afl_transport_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_transport_tests PRIVATE src)
target_compile_options(afl_transport_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_transport_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME transport COMMAND afl_transport_tests)

add_executable(afl_bank_tests tests/bank_test.cpp src/sim/Ledger.cpp)
target_link_libraries(afl_bank_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_bank_tests PRIVATE src)
target_compile_options(afl_bank_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_bank_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME bank COMMAND afl_bank_tests)

add_executable(afl_time_tests tests/time_test.cpp src/sim/GameClock.cpp src/sim/Scheduler.cpp src/sim/Careers.cpp
               src/sim/TimeSession.cpp src/sim/Ledger.cpp src/sim/Aging.cpp src/sim/Utilities.cpp
               src/sim/Banking.cpp src/sim/School.cpp)
target_link_libraries(afl_time_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_time_tests PRIVATE src)
target_compile_options(afl_time_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_time_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME time COMMAND afl_time_tests)

# École : inscription, journée de classe, notes, devoirs, bulletin, examens, université, frais, avec l'horloge.
add_executable(afl_school_tests tests/school_test.cpp src/sim/School.cpp src/sim/GameClock.cpp src/sim/Scheduler.cpp
               src/sim/Careers.cpp src/sim/TimeSession.cpp src/sim/Ledger.cpp src/sim/Aging.cpp src/sim/Utilities.cpp
               src/sim/Banking.cpp)
target_link_libraries(afl_school_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_school_tests PRIVATE src)
target_compile_definitions(afl_school_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_school_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_school_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME school COMMAND afl_school_tests)

# Besoins : baisse dans le temps, effets des actions, autonomie (choix de l'action utile), sauvegarde.
add_executable(afl_needs_tests tests/needs_test.cpp src/sim/Needs.cpp)
target_link_libraries(afl_needs_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_needs_tests PRIVATE src)
target_compile_definitions(afl_needs_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_needs_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_needs_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME needs COMMAND afl_needs_tests)

# Tatouages : sauvegarde, cartes des zones, encre posée au bon endroit, bracelets, vrai catalogue.
add_executable(afl_tattoos_tests tests/tattoos_test.cpp src/cas/Tattoos.cpp src/cas/Appearance.cpp src/cas/Catalog.cpp
    src/cas/NameBank.cpp)
target_link_libraries(afl_tattoos_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_tattoos_tests PRIVATE src)
target_compile_definitions(afl_tattoos_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_tattoos_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_tattoos_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME tattoos COMMAND afl_tattoos_tests)

# Météo (climat de Dakar) : déterministe, saisons, températures, pluie.
add_executable(afl_weather_tests tests/weather_test.cpp src/sim/Weather.cpp src/sim/Needs.cpp src/sim/GameClock.cpp)
target_link_libraries(afl_weather_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_weather_tests PRIVATE src)
target_compile_definitions(afl_weather_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_weather_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_weather_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME weather COMMAND afl_weather_tests)

# Ciel : course du soleil et de la lune, étoiles, couleurs de l'heure, constantes du ciel dessiné.
add_executable(afl_citywalk_tests tests/citywalk_test.cpp src/world/CityWalk.cpp src/world/Neighborhood.cpp)
target_link_libraries(afl_citywalk_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_citywalk_tests PRIVATE src)
target_compile_definitions(afl_citywalk_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_citywalk_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_citywalk_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME citywalk COMMAND afl_citywalk_tests)

add_executable(afl_sky_tests tests/sky_test.cpp src/world/SkyTuning.cpp src/world/Neighborhood.cpp)
target_link_libraries(afl_sky_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_sky_tests PRIVATE src)
target_compile_definitions(afl_sky_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_sky_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_sky_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME sky COMMAND afl_sky_tests)

# Factures (Dakar) : électricité prépayée, eau, taxe foncière, via le registre des transactions.
add_executable(afl_utilities_tests tests/utilities_test.cpp src/sim/Utilities.cpp src/sim/Ledger.cpp)
target_link_libraries(afl_utilities_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_utilities_tests PRIVATE src)
target_compile_definitions(afl_utilities_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_utilities_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_utilities_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME utilities COMMAND afl_utilities_tests)

# Émotions : modificateurs d'humeur, conditions, émotion dominante, sauvegarde.
add_executable(afl_emotions_tests tests/emotions_test.cpp src/sim/Emotions.cpp src/sim/Needs.cpp)
target_link_libraries(afl_emotions_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_emotions_tests PRIVATE src)
target_compile_definitions(afl_emotions_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_emotions_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_emotions_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME emotions COMMAND afl_emotions_tests)

add_executable(afl_social_tests tests/social_test.cpp src/sim/Social.cpp)
target_link_libraries(afl_social_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_social_tests PRIVATE src)
target_compile_definitions(afl_social_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_social_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_social_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME social COMMAND afl_social_tests)

add_executable(afl_messaging_tests tests/messaging_test.cpp src/sim/Messaging.cpp src/sim/Social.cpp)
target_link_libraries(afl_messaging_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_messaging_tests PRIVATE src)
target_compile_definitions(afl_messaging_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_messaging_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_messaging_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME messaging COMMAND afl_messaging_tests)

add_executable(afl_games_tests tests/games_test.cpp src/sim/FourInRow.cpp src/sim/Quiz.cpp src/sim/Ludo.cpp src/sim/Billiards.cpp
               src/sim/MiniGames.cpp)
target_link_libraries(afl_games_tests PRIVATE nlohmann_json::nlohmann_json)
target_link_libraries(afl_games_tests PRIVATE afl_engine)
target_include_directories(afl_games_tests PRIVATE src)
target_compile_definitions(afl_games_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_games_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_games_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME games COMMAND afl_games_tests)

add_executable(afl_careers_tests tests/careers_test.cpp src/sim/Careers.cpp)
target_link_libraries(afl_careers_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_careers_tests PRIVATE src)
target_compile_definitions(afl_careers_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_careers_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_careers_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME careers COMMAND afl_careers_tests)

# Recrutement : compétences exigées, diplômes et certificats, réponse différée aux heures de bureau, cours du soir.
add_executable(afl_recruiting_tests tests/recruiting_test.cpp src/sim/Recruiting.cpp src/sim/Careers.cpp src/sim/School.cpp
               src/sim/Ventures.cpp src/sim/Ledger.cpp)
target_link_libraries(afl_recruiting_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_recruiting_tests PRIVATE src)
target_compile_definitions(afl_recruiting_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_recruiting_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_recruiting_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME recruiting COMMAND afl_recruiting_tests)

add_executable(afl_banking_tests tests/banking_test.cpp src/sim/Banking.cpp src/sim/Ledger.cpp)
target_link_libraries(afl_banking_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_banking_tests PRIVATE src)
target_compile_definitions(afl_banking_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_banking_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_banking_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME banking COMMAND afl_banking_tests)

add_executable(afl_palabre_tests tests/palabre_test.cpp src/sim/SocialFeed.cpp src/sim/Social.cpp)
target_link_libraries(afl_palabre_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_palabre_tests PRIVATE src)
target_compile_definitions(afl_palabre_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_palabre_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_palabre_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME palabre COMMAND afl_palabre_tests)

add_executable(afl_apps_tests tests/apps_test.cpp src/sim/StockMarket.cpp src/sim/Household.cpp src/sim/Ventures.cpp src/sim/LifeApps.cpp
               src/sim/Ledger.cpp src/sim/Blink.cpp src/sim/EGov.cpp src/sim/News.cpp src/sim/CityCouples.cpp src/sim/Aging.cpp)
target_link_libraries(afl_apps_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_apps_tests PRIVATE src)
target_compile_definitions(afl_apps_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_apps_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_apps_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME apps COMMAND afl_apps_tests)

add_executable(afl_autonomy_tests tests/autonomy_test.cpp src/sim/Autonomy.cpp src/sim/Needs.cpp)
target_link_libraries(afl_autonomy_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_autonomy_tests PRIVATE src)
target_compile_definitions(afl_autonomy_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_autonomy_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_autonomy_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME autonomy COMMAND afl_autonomy_tests)

# Localisation : module (secours, paramètres, pluriels, genre, formats) et cohérence des fichiers data/lang
# avec les documents de l'interface et les données de tuning.
add_executable(afl_i18n_tests tests/localization_test.cpp src/i18n/Localization.cpp)
target_link_libraries(afl_i18n_tests PRIVATE afl_engine)
target_include_directories(afl_i18n_tests PRIVATE src)
target_compile_definitions(afl_i18n_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_i18n_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_options(afl_i18n_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME localization COMMAND afl_i18n_tests)

# Travail sur place (sim/Shift) : demandes du service, performance de la journée jouée.
add_executable(afl_shift_tests tests/shift_test.cpp src/sim/Shift.cpp src/sim/Careers.cpp)
target_link_libraries(afl_shift_tests PRIVATE afl_engine nlohmann_json::nlohmann_json)
target_include_directories(afl_shift_tests PRIVATE src)
target_compile_definitions(afl_shift_tests PRIVATE AFL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(afl_shift_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_options(afl_shift_tests PRIVATE ${AFL_STATIC_LINK})
add_test(NAME shift COMMAND afl_shift_tests)
