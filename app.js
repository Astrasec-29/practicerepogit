const API = 'http://localhost:5000/api/students';

const form = document.getElementById('studentForm');
const tableBody = document.getElementById('studentTable');
const message = document.getElementById('message');

// Show a message to the user (green for success, red for errors)
function showMessage(text, isError) {
  message.textContent = text;
  message.className = isError ? 'error' : 'success';
}

// Fetch all students and show them in the table
async function loadStudents() {
  try {
    const res = await fetch(API);
    const students = await res.json();

    tableBody.innerHTML = '';
    students.forEach(student => {
      const row = document.createElement('tr');

      // textContent is used (not innerHTML) so names can't inject HTML
      addCell(row, student.rollno);
      addCell(row, student.name);
      addCell(row, student.marks);

      const actionCell = document.createElement('td');
      const button = document.createElement('button');
      button.textContent = 'Delete';
      button.className = 'delete-btn';
      button.addEventListener('click', () => deleteStudent(student.rollno));
      actionCell.appendChild(button);
      row.appendChild(actionCell);

      tableBody.appendChild(row);
    });
  } catch (err) {
    showMessage('Could not reach the server. Is server.exe running?', true);
  }
}

function addCell(row, value) {
  const td = document.createElement('td');
  td.textContent = value;
  row.appendChild(td);
}

// Add a new student when the form is submitted
form.addEventListener('submit', async (e) => {
  e.preventDefault();

  // URLSearchParams sends data in the same format as an HTML form
  const body = new URLSearchParams({
    rollno: document.getElementById('rollno').value,
    name: document.getElementById('name').value,
    marks: document.getElementById('marks').value
  });

  try {
    const res = await fetch(API, { method: 'POST', body });
    const data = await res.json();

    if (!res.ok) {
      showMessage(data.error, true);
      return;
    }

    showMessage('Student added successfully!', false);
    form.reset();
    loadStudents();
  } catch (err) {
    showMessage('Could not reach the server.', true);
  }
});

// Delete a student by roll number
async function deleteStudent(rollno) {
  if (!confirm(`Delete student with roll no ${rollno}?`)) return;

  try {
    const res = await fetch(`${API}/${rollno}`, { method: 'DELETE' });
    const data = await res.json();

    if (!res.ok) {
      showMessage(data.error, true);
      return;
    }

    showMessage('Student deleted.', false);
    loadStudents();
  } catch (err) {
    showMessage('Could not reach the server.', true);
  }
}

// Load the table as soon as the page opens
loadStudents();