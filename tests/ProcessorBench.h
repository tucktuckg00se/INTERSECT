#pragma once

// `IntersectProcessorTests bench`: how long an audio block takes with 31 notes sounding. Not run by
// ctest; compare two builds on the same quiet machine, one right after the other.
namespace ProcessorBench
{
void run();
}
