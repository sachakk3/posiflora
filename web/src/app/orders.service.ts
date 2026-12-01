import { Injectable, inject } from '@angular/core';
import { HttpClient, HttpResponse } from '@angular/common/http';
import { Observable } from 'rxjs';
import { ImportResult, Order } from './order.model';

@Injectable({ providedIn: 'root' })
export class OrdersService {
  private readonly http = inject(HttpClient);
  private readonly base = '/api';

  list(): Observable<{ orders: Order[] }> {
    return this.http.get<{ orders: Order[] }>(`${this.base}/orders`);
  }

  // Send the raw file text verbatim as application/json so the server sees the
  // exact marketplace document. observe:'response' keeps the status code (201
  // created vs 200 already existed) available to the caller.
  importRaw(rawText: string): Observable<HttpResponse<ImportResult>> {
    return this.http.post<ImportResult>(`${this.base}/orders/import`, rawText, {
      headers: { 'Content-Type': 'application/json' },
      observe: 'response',
    });
  }
}
