# zipf_plot.py
import csv
import numpy as np
import matplotlib.pyplot as plt

ranks, freqs = [], []
with open('data/zipf.csv', encoding='utf-8') as f:
    # файл табулированный: term\t rank\t freq
    next(f)  # заголовок
    for line in f:
        line = line.rstrip('\n')
        if not line: continue
        term, r, fr = line.rsplit('\t', 2)
        ranks.append(int(r))
        freqs.append(int(fr))

ranks = np.array(ranks)
freqs = np.array(freqs)

# ---- Закон Ципфа: f(r) = C / r^α ----
# Подгонка α, C методом наименьших квадратов в log-log:
# log f = log C - α · log r
log_r = np.log(ranks)
log_f = np.log(freqs)
A = np.vstack([np.ones_like(log_r), -log_r]).T
coef = np.linalg.lstsq(A, log_f, rcond=None)[0]
logC, alpha = coef
C = np.exp(logC)
print(f"Zipf: C = {C:.2f}, alpha = {alpha:.4f}")

# ---- График ----
plt.figure(figsize=(9, 7))
plt.loglog(ranks, freqs, '.', markersize=2, color='#1f77b4', label='корпус')
plt.loglog(ranks, C / ranks**alpha, '--', color='red',
           label=f'Ципф: f = {C:.0f} / r^{alpha:.3f}')

plt.xlabel('Ранг терма (log)')
plt.ylabel('Частота (log)')
plt.title('Распределение частот термов (log-log)')
plt.grid(True, which='both', alpha=0.3)
plt.legend()
plt.tight_layout()
plt.savefig('zipf.png', dpi=150)
print("saved zipf.png")