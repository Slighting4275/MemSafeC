/* The digraphs <: :> <% %> %: %:%: in every place where their usual spelling works. */
%:include <stdint.h>
%:define JOIN(a, b) a %:%: b
%:define PASTE(a, b) a##b
%:define STRING(x) %:x

<:<:nodiscard:>:> static int32_t pick(const int32_t v<:_Slice:>, size_t i) <%
    return i < v.len ? v<:i:> : -1;
%>

[<:nodiscard("mixed"):>] static int32_t same(int32_t x) { return x; }

int main(void) <%
    size_t at<:3:> = <% 1, 2, 0 %>;
    int32_t grid<:2:><:2:> = <% <% 4, 5 %>, { 6, 7 } %>;
    size_t JOIN(x, y) = at<:at<:2:>:>;
    int32_t c PASTE(<, :)2 PASTE(:, >) = { 8, 9 };
    /* The two ends of `]]` in either spelling, and a digraph in a string. */
    if (xy != 1 || at[at[0:>] != 2 || at[at<:0]:> != 2 || at<:at[0:>:> != 2) return 1;
    if (grid<:1:>[at<:2:>] != 6 || pick(c<:..:>, 1) != 9 || same(7 %4) != 3) return 2;
    const uint8_t[_Slice] text = STRING(<: %:%:);
    if (text<:0:> != '<' || text<:3:> != '%' || text.len != 7) return 3;
    return 0;
%>
