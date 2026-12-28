const form = document.getElementById('sample-form');
const temperatureInput = document.getElementById('temperature');
const humidityInput = document.getElementById('humidity');
const lastAhDisplay = document.getElementById('last-ah');
const randomButton = document.getElementById('random-sample');
const ctx = document.getElementById('ah-chart').getContext('2d');

const labels = [];
const values = [];

const chart = new Chart(ctx, {
  type: 'line',
  data: {
    labels,
    datasets: [
      {
        label: 'Absolute humidity (g/m³)',
        data: values,
        borderColor: '#2563eb',
        backgroundColor: 'rgba(37, 99, 235, 0.15)',
        tension: 0.35,
        pointRadius: 4,
        pointBackgroundColor: '#2563eb',
        fill: true,
      },
    ],
  },
  options: {
    responsive: true,
    plugins: {
      legend: { display: true },
      tooltip: {
        callbacks: {
          label: (context) => `${context.parsed.y.toFixed(2)} g/m³`,
        },
      },
    },
    scales: {
      x: {
        title: { display: true, text: 'Sample' },
      },
      y: {
        beginAtZero: true,
        title: { display: true, text: 'Absolute humidity (g/m³)' },
      },
    },
  },
});

function calculateAbsoluteHumidity(tempC, rhPercent) {
  const tempK = tempC + 273.15;
  const saturationVaporPressure = 6.112 * Math.exp((17.67 * tempC) / (tempC + 243.5));
  const vaporPressure = saturationVaporPressure * (rhPercent / 100);
  const ah = (2.1674 * vaporPressure * 100) / tempK;
  return ah;
}

function addSample(tempC, rhPercent) {
  const ah = calculateAbsoluteHumidity(tempC, rhPercent);
  const sampleLabel = `T ${tempC.toFixed(1)}°C / RH ${rhPercent.toFixed(1)}%`;

  labels.push(sampleLabel);
  values.push(ah);
  chart.update();
  lastAhDisplay.textContent = `${ah.toFixed(2)} g/m³`;
}

form.addEventListener('submit', (event) => {
  event.preventDefault();
  const tempC = parseFloat(temperatureInput.value);
  const humidity = parseFloat(humidityInput.value);

  if (Number.isNaN(tempC) || Number.isNaN(humidity)) {
    return;
  }
  addSample(tempC, humidity);
});

randomButton.addEventListener('click', () => {
  const tempC = Math.random() * 25 + 5;
  const humidity = Math.random() * 40 + 30;
  temperatureInput.value = tempC.toFixed(1);
  humidityInput.value = humidity.toFixed(1);
  addSample(tempC, humidity);
});

addSample(parseFloat(temperatureInput.value), parseFloat(humidityInput.value));
