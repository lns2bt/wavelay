#pragma once

class QDateTime;

// How far the moon is through its phases: 0 is new, a quarter is the first
// quarter, a half is full.
double moonPhase(const QDateTime &when);
