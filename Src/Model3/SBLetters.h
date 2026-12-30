/*
 * SBLetters.h
 *
 * The names the character data has no picture of, JUNIOR, AKEMI and PONMI, drawn from strokes.
 */
#ifndef INCLUDED_SBLETTERS_H
#define INCLUDED_SBLETTERS_H

#include <algorithm>
#include <cmath>
#include <vector>

namespace SBChars
{
  // how far (x, y) is from the strokes of the text; a letter is 1 high and 0.6 wide, the next begins at 0.88
  inline float LetterDistance(const char *text, float x, float y)
  {
    using P = std::vector<float>;                            // x, y of a line's points; < -0.5: the pen is lifted
    static const P J = { .6f,0, .6f,.75f, .45f,1, .15f,1, 0,.75f }, U = { 0,0, 0,.8f, .15f,1, .45f,1, .6f,.8f, .6f,0 }, N = { 0,1, 0,0, .6f,1, .6f,0 },
      I = { .3f,0, .3f,1 }, O = { .15f,0, .45f,0, .6f,.2f, .6f,.8f, .45f,1, .15f,1, 0,.8f, 0,.2f, .15f,0 },
      R = { 0,1, 0,0, .45f,0, .6f,.15f, .6f,.4f, .45f,.55f, 0,.55f, -1,-1, .3f,.55f, .6f,1 }, A = { 0,1, .3f,0, .6f,1, -1,-1, .1f,.68f, .5f,.68f },
      K = { 0,0, 0,1, -1,-1, .6f,0, 0,.6f, -1,-1, .2f,.4f, .6f,1 }, E = { .6f,0, 0,0, 0,1, .6f,1, -1,-1, 0,.5f, .5f,.5f }, M = { 0,1, 0,0, .3f,.6f, .6f,0, .6f,1 },
      B = { 0,1, 0,0, .45f,0, .6f,.15f, .6f,.4f, .45f,.55f, 0,.55f };   // the letter P
    float best = 1e9f;
    for (int n = 0; text[n]; n++)
    {
      const char c = text[n]; const float ox = n * 0.88f;
      const P &p = c == 'J' ? J : c == 'U' ? U : c == 'N' ? N : c == 'I' ? I : c == 'O' ? O : c == 'R' ? R : c == 'A' ? A : c == 'K' ? K : c == 'E' ? E : c == 'P' ? B : M;
      for (size_t i = 0; i + 3 < p.size(); i += 2)
      {
        if (p[i] < -0.5f || p[i + 2] < -0.5f) continue;
        const float ax = p[i] + ox, ay = p[i + 1], dx = p[i + 2] - p[i], dy = p[i + 3] - ay;
        const float t = std::clamp(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
        best = std::min(best, std::hypot(x - ax - t * dx, y - ay - t * dy));
      }
    }
    return best;
  }
}

#endif // INCLUDED_SBLETTERS_H
