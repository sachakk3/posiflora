export type OrderStatus = 'new' | 'issued';

export interface Order {
  external_id: string;
  status: OrderStatus;
  created_at: string;
  updated_at: string;
  customer: string;
  total: number;
  currency: string;
  item_count: number;
}

export interface ImportResult {
  order: Order;
  already_exists: boolean;
}
