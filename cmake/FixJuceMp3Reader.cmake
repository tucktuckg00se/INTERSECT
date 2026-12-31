# Corrects mistakes in JUCE's MP3 reader (JUCE 9.0.7, and its develop branch in December 2026), in our checkout
# of JUCE, until they are fixed there. With these it gives the same sound as mpg123, whose code has the same
# lines without the mistakes (layer3.c). Configuring stops when a line is no longer there: check then whether
# JUCE has fixed it, and remove the correction here.

set(_file "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/modules/juce_audio_formats/codecs/juce_MP3AudioFormat.cpp")
file(READ "${_file}" _code)
set(_original "${_code}")

function(correct_line wrong right)
    string(REPLACE "${wrong}" "${right}" _code "${_code}")
    string(FIND "${_code}" "${right}" _found)
    if(_found EQUAL -1)
        message(FATAL_ERROR "JUCE's MP3 reader has changed, see cmake/FixJuceMp3Reader.cmake. Not found: ${wrong}")
    endif()
    set(_code "${_code}" PARENT_SCOPE)
endfunction()

# Short sounds such as drum hits: the third of three windows was ignored, which can drop their highs.
correct_line("jmax (max[0], max[1], max[3]) + 1"
             "jmax (max[0], max[1], max[2] /* Intersect: was max[3] */) + 1")

# Intensity stereo, which some older MP3s with low bitrates use. Short sounds: the wrong part of the right
# channel was replaced (sfb is 12 the second time), and the highest band even when it has its own sound.
correct_line("auto index = (uint32) sb + lwin;"
             "auto index = (uint32) bi.shortIndex[sfb] /* Intersect: was sb */ + lwin;")
correct_line("auto p = scaleFactors[11 * 3 + lwin - mixedBlockFlag];"
             "if (sfb > 12) continue; /* Intersect */ auto p = (int) scaleFactors[11 * 3 + lwin - mixedBlockFlag];")

# Intensity stereo when the right channel has its own sound in every band: nothing is left to replace.
correct_line("int index = bi.longIndex[maxBandl];"
             "if (maxBandl > 21) return; /* Intersect */ int index = (int) bi.longIndex[maxBandl];")

if(NOT "${_code}" STREQUAL "${_original}")
    file(WRITE "${_file}" "${_code}")
endif()
