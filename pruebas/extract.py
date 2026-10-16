import re, sys

src = sys.argv[1]
dst = sys.argv[2]

s = open(src, encoding="utf-8").read()

anchor = "const char* getHTML() {"
i = s.rindex(anchor)
j = s.index('R"rawliteral(', i) + len('R"rawliteral(')
k = s.index(')rawliteral";', j)
html = s[j:k]

m = re.search(r"<script>(.*?)</script>", html, re.S)
if not m:
    print("no <script> encontrado")
    sys.exit(1)

js = m.group(1)
open(dst, "w", encoding="utf-8").write(js)
print("html bytes:", len(html))
print("js bytes:", len(js))
print("script blocks:", len(re.findall(r"<script>", html)))
