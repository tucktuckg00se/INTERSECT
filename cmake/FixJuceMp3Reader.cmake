# Corrects mistakes in JUCE's MP3 reader (JUCE 9.0.7, and its develop branch in December 2026), in our checkout
# of JUCE, until they are fixed there. With these it gives the same sound as mpg123, whose code has the same
# lines without the mistakes (layer3.c). Configuring stops when a line is no longer there: check then whether
# JUCE has fixed it, and remove the correction here.

set(_file "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/modules/juce_audio_formats/codecs/juce_MP3AudioFormat.cpp")
file(READ "${_file}" _code)
set(_original "${_code}")

function(correct_line wrong right)
    string(FIND "${_code}" "${right}" _found)
    if(_found EQUAL -1) # not corrected yet
        string(REPLACE "${wrong}" "${right}" _code "${_code}")
        string(FIND "${_code}" "${right}" _found)
    endif()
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

# Intensity stereo below 32 kHz: a band's position can be up to 31 there, and "no position" isn't 7 but the highest
# value that fits in its bits. Those are noted while reading, and all become 31, which is never a real position.
correct_line("float tan1_1[16], tan2_1[16], tan1_2[16], tan2_2[16];"
             "float tan1_1[32], tan2_1[32], tan1_2[32], tan2_2[32]; /* Intersect: was 16 */")
correct_line("float pow1_1[2][16], pow2_1[2][16], pow1_2[2][16], pow2_2[2][16];"
             "float pow1_1[2][32], pow2_1[2][32], pow1_2[2][32], pow2_2[2][32]; /* Intersect: was 16 */")
correct_line("for (i = 0; i < 16; ++i)"
             "for (i = 0; i < 32 /* Intersect: was 16 */; ++i)")
correct_line("uint32 scaleFactorCompression, blockType, mixedBlockFlag;"
             "uint32 scaleFactorCompression, blockType, mixedBlockFlag; uint64 noPosition = 0; /* Intersect */")
correct_line("granule.preflag = (len >> 15) & 1;"
             "granule.preflag = (len >> 15) & 1; granule.noPosition = 0; const auto* const first = scf; /* Intersect */")
correct_line("*scf++ = (int) getBitsUnchecked (num);"
             "{ *scf = (int) getBitsUnchecked (num); if (*scf == (1 << num) - 1) granule.noPosition |= (uint64) 1 << (scf - first); ++scf; } /* Intersect */")
correct_line("granule.doIStereo (hybridIn, scaleFactors[1], frame.sampleRateIndex, msStereo, frame.lsf);"
             "{ for (int i = 0; frame.lsf != 0 && i < 39; ++i) if (((granule.noPosition >> i) & 1) != 0) scaleFactors[1][i] = 31; /* Intersect */ granule.doIStereo (hybridIn, scaleFactors[1], frame.sampleRateIndex, msStereo, frame.lsf); }")
correct_line("if (p != 7)"
             "if (p != (lsf != 0 ? 31 : 7) /* Intersect: was 7 */)")

if(NOT "${_code}" STREQUAL "${_original}")
    file(WRITE "${_file}" "${_code}")
endif()
