import re
FIND_LC = "The Law Commission of India estimates that at least half of road-crash deaths could be prevented if the victim reaches a hospital within the first hour."
NEW_LC = "India's road transport minister, citing an AIIMS-Delhi-led committee (2026), says about 30% of road-crash victims, roughly 50,000 lives a year, could be saved with immediate hospital care."

p = '../README.md'
s = open(p, encoding='utf-8').read()
assert FIND_LC in s
s = s.replace(FIND_LC, NEW_LC)
s = s.replace("In India alone two-wheeler riders died about 75,000 times in 2022.", "In India alone more than 80,000 two-wheeler riders died in 2024.")
a = s.index("* Law Commission of India, 201st Report (2006)")
b = s.index("\n", a)
s = s[:a] + ("* AIIMS-Delhi-led committee finding (about 30% of road-crash victims savable with immediate care, about 50,000 lives a year), "
             "as cited by the Road Transport Minister in 2026 ([report](https://newswav.com/article/delhi-timely-treatment-could-prevent-50k-road-deaths-says-nitin-gadkari-A2606_Y3Q8mf)). "
             "Older estimate: Law Commission of India, 201st Report (2006), at least 50%.") + s[b:]
s = s.replace("* India 2022: ~75,000 two-wheeler deaths, 44% of 168,491", "* India 2024: more than 80,000 two-wheeler rider deaths (tallies differ: 81,740 to 84,599). India 2022: ~75,000, 44% of 168,491")
open(p, 'w', encoding='utf-8', newline='\n').write(s)

p = '../docs/PRODUCT.md'
s = open(p, encoding='utf-8').read()
a = "Indian authorities cite the Law Commission's estimate that at least half of road deaths could be avoided with hospital care inside the golden hour."
assert a in s
s = s.replace(a, "India's road transport minister, citing an AIIMS-Delhi-led committee (2026), says about 30% of road-crash victims could be saved with immediate hospital care, roughly 50,000 lives a year.")
s = s.replace("two-wheeler riders were about 75,000 of 168,491 road deaths in 2022", "more than 80,000 two-wheeler riders died in 2024")
open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('ok')
