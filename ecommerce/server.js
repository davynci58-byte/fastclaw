const express = require('express');
const path = require('path');
const fs = require('fs');

const app = express();
const PORT = 9090;
const BASE_PATH = process.env.BASE_PATH || '';
const PUBLIC_DIR = path.join(__dirname, 'public');

app.use(express.json());

// Product catalog
const products = [
  { id: 1, name: 'Premium Headphones', price: 79.99, image: 'https://placehold.co/300x300/1a1a2e/e94560?text=Headphones', category: 'Electronics' },
  { id: 2, name: 'Leather Wallet', price: 49.99, image: 'https://placehold.co/300x300/16213e/0f3460?text=Wallet', category: 'Accessories' },
  { id: 3, name: 'Smart Watch', price: 199.99, image: 'https://placehold.co/300x300/533483/e94560?text=Watch', category: 'Electronics' },
  { id: 4, name: 'Running Shoes', price: 89.99, image: 'https://placehold.co/300x300/2d4059/ea5455?text=Shoes', category: 'Sports' },
  { id: 5, name: 'Cotton T-Shirt', price: 24.99, image: 'https://placehold.co/300x300/3b1857/e94560?text=T-Shirt', category: 'Clothing' },
  { id: 6, name: 'Backpack', price: 59.99, image: 'https://placehold.co/300x300/1b262c/0f4c75?text=Backpack', category: 'Accessories' },
  { id: 7, name: 'Wireless Mouse', price: 34.99, image: 'https://placehold.co/300x300/222831/00adb5?text=Mouse', category: 'Electronics' },
  { id: 8, name: 'Desk Lamp', price: 44.99, image: 'https://placehold.co/300x300/393e46/ffd369?text=Lamp', category: 'Home' },
  { id: 9, name: 'Sunglasses', price: 29.99, image: 'https://placehold.co/300x300/2c2c54/b5626c?text=Sunglasses', category: 'Accessories' },
  { id: 10, name: 'Yoga Mat', price: 19.99, image: 'https://placehold.co/300x300/1a3c34/4c9f70?text=Yoga+Mat', category: 'Sports' },
];

// API: Get all products
app.get(BASE_PATH + '/api/products', (req, res) => {
  const { category } = req.query;
  if (category) {
    return res.json(products.filter(p => p.category.toLowerCase() === category.toLowerCase()));
  }
  res.json(products);
});

// API: Get single product
app.get(BASE_PATH + '/api/products/:id', (req, res) => {
  const product = products.find(p => p.id === parseInt(req.params.id));
  if (!product) return res.status(404).json({ error: 'Product not found' });
  res.json(product);
});

// API: Get categories
app.get(BASE_PATH + '/api/categories', (req, res) => {
  const cats = [...new Set(products.map(p => p.category))];
  res.json(cats);
});

// Serve frontend
function serveIndex(req, res) {
  const html = fs.readFileSync(path.join(PUBLIC_DIR, 'index.html'), 'utf-8');
  const injected = html.replace(
    '</head>',
    `  <script>window.BASE_PATH = ${JSON.stringify(BASE_PATH)};</script>\n</head>`
  );
  res.send(injected);
}

app.get(BASE_PATH + '/', serveIndex);
app.get(BASE_PATH + '/index.html', serveIndex);
if (!BASE_PATH) {
  app.get('*', serveIndex);
}

// Serve static files from public with base path awareness
app.use(BASE_PATH, express.static(PUBLIC_DIR));

app.listen(PORT, '0.0.0.0', () => {
  console.log(`⚔️ Knight's Bazaar running at http://localhost:${PORT} (BASE_PATH=${JSON.stringify(BASE_PATH)})`);
});
