import { Component, OnDestroy, OnInit, inject, signal } from '@angular/core';
import { ImportResult, Order } from './order.model';
import { OrdersService } from './orders.service';

type ImportMessage = { kind: 'ok' | 'exists' | 'error'; text: string };

@Component({
  selector: 'app-root',
  standalone: true,
  templateUrl: './app.component.html',
  styleUrl: './app.component.css',
})
export class AppComponent implements OnInit, OnDestroy {
  private readonly ordersService = inject(OrdersService);

  readonly orders = signal<Order[]>([]);
  readonly importing = signal(false);
  readonly importMessage = signal<ImportMessage | null>(null);
  readonly lastUpdated = signal<Date | null>(null);
  readonly selectedFile = signal<File | null>(null);

  private timer: ReturnType<typeof setInterval> | undefined;

  ngOnInit(): void {
    this.load();
    // Auto-poll so the manager sees issuance performed at the POS without
    // pressing anything. The manual "Обновить" button remains the explicit path.
    this.timer = setInterval(() => this.load(), 3000);
  }

  ngOnDestroy(): void {
    if (this.timer) {
      clearInterval(this.timer);
    }
  }

  load(): void {
    this.ordersService.list().subscribe({
      next: (r) => {
        this.orders.set(r.orders);
        this.lastUpdated.set(new Date());
      },
      error: () => {
        /* keep the last good list on transient failures */
      },
    });
  }

  onFileSelected(event: Event): void {
    const input = event.target as HTMLInputElement;
    this.selectedFile.set(input.files?.[0] ?? null);
    this.importMessage.set(null);
  }

  importOrder(): void {
    const file = this.selectedFile();
    if (!file || this.importing()) {
      return;
    }
    this.importing.set(true);
    this.importMessage.set(null);

    file
      .text()
      .then((text) => {
        this.ordersService.importRaw(text).subscribe({
          next: (resp) => {
            const body = resp.body as ImportResult;
            this.importMessage.set(
              body?.already_exists
                ? { kind: 'exists', text: 'Заказ уже был импортирован' }
                : { kind: 'ok', text: 'Заказ создан' },
            );
            this.importing.set(false);
            this.load();
          },
          error: (err) => {
            const msg = err?.error?.error ?? err?.message ?? 'неизвестная ошибка';
            this.importMessage.set({ kind: 'error', text: `Ошибка: ${msg}` });
            this.importing.set(false);
          },
        });
      })
      .catch((e) => {
        this.importMessage.set({ kind: 'error', text: `Ошибка чтения файла: ${e}` });
        this.importing.set(false);
      });
  }

  statusLabel(status: string): string {
    switch (status) {
      case 'issued':
        return 'Выдан';
      case 'new':
        return 'Новый';
      default:
        return status;
    }
  }

  formatDate(iso: string): string {
    return new Date(iso).toLocaleString('ru-RU');
  }

  updatedText(): string {
    const t = this.lastUpdated();
    return t ? t.toLocaleTimeString('ru-RU') : '—';
  }
}
